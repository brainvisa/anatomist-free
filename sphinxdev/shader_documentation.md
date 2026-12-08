# Anatomist shader module system

Nov 23, 2026 · @jordan

## Overview

In Anatomist 7.0, every object is drawn by a GLSL program built from templates and named shader modules; plugins can add their own modules without changing Anatomist.

- **Always-on shaders.** The fixed-function pipeline and the old `Shader` class are gone. Depth peeling, per-object clip planes and color-by-normals rely on this.
- **Templates + modules.** Anatomist ships shader templates (`main.vs.glsl`, `main.gs.glsl`, `main.fs.glsl`) with placeholders. A *module* fills those placeholders with GLSL: one illumination model (Blinn-Phong by default) and any number of effects (depth peeling, plugin effects).
- **Open registry.** Modules are identified by name (`"anatomist.blinnPhong"`, `"myplugin.contour"`) and registered at startup, by Anatomist for its own modules and by plugins in `Module::shaderModulesDeclaration()`.
- **Compiled once.** Each combination of modules and templates is compiled once and cached; objects with the same combination share the program.
- **Three ways to write a module:** a C++ class, a sectioned `.glsl` file without C++, or a complete program of your own that opts into the pipeline.
- **Parameters.** A module can declare adjustable values; Anatomist stores them per object, declares the uniforms and sets them before drawing, with no recompilation.
- **Material for everyone.** The object material is sent to every program, so any module, C++ or `.glsl`, can read it.
- **Window effects.** A window can add effects to every object it draws: depth peeling and fog work this way.
- **Live control.** A Shader tab in the Rendering window and a `SetShader` command change modules and parameters while Anatomist runs; module files and templates are reloaded as soon as they are saved.

## How a shader program is built

For each object, Anatomist derives a program key from the object and the window, and asks the cache for the matching program, which is built only the first time.

&#91;embedded content: building a shader program · registry, key, cache, builder, draw\]

1. **At startup**, Anatomist and each plugin register their modules in `ShaderModuleRegistry`, in C++ or as `.glsl` files.
2. **For each object**, `RenderContext` builds a `ShaderProgramKey`: the rendering pipeline, the object's module names and templates, plus `anatomist.depthPeeling` when the window uses depth peeling.
3. **`ShaderProgramCache`** returns the program of that key. On the first request, `dynamicShaderBuilder` reads the templates, sorts the modules (illumination model, then effects by phase and name), fills the placeholders of each stage and compiles. Failures are cached too, so an error is reported once.
4. **Drawing.** Objects are grouped by program; each program is bound once per group. Before each object, Anatomist sets the generic uniforms (textures, clip planes, draw index), the module parameters, then calls the modules' `setupObjectUniforms()`.

## Shader modules

A module (`IShaderModule`) is a named piece of GLSL, of one of two kinds, that the builder inserts into the templates at fixed places.

| Kind | `ShaderKind` | Per object | Example |
| --- | --- | --- | --- |
| Illumination model | `Illumination` | At most one | `anatomist.blinnPhong` (default) |
| Effect | `Effect` | Any number, ordered | `anatomist.depthPeeling`, `myplugin.contour` |

**Effect order.** Effects run in the order of their phase, then of their name. The name only breaks ties, so the generated code never depends on plugin load order.

| `EffectPhase` | Purpose | Examples |
| --- | --- | --- |
| `Discard` | removes fragments | masks |
| `Color` (default) | changes the color | tint, contour, toon |
| `Atmosphere` | depends on depth or scene | fog |
| `Output` | reserved to Anatomist, always last | depth peeling |

**Where the code goes.** A module returns its code with `snippet(stage, slot)`. `stage` is `Vertex`, `Geometry` or `Fragment`. Each slot matches two placeholders in every template, `{Illumination Model <Slot>}` and `{Effect <Slot>}`:

| `ShaderSlot` | Placed | Notes |
| --- | --- | --- |
| `Uniforms` | file scope, top | uniforms, `#define` |
| `Functions` | file scope, after uniforms | functions |
| `Begin` | first statement of `main()` | runs on every path, before any early `return` |
| `Call` | in `main()` | fragment: once `color` is computed; vertex: once the position is computed; geometry: once per emitted vertex, just before `EmitVertex()` |

**Template variables.** Snippets may use the template variables, which are therefore part of the public API: `color` and `normal` (fragment), `gl_Position`, `v_eyeVertexPosition`, `v_color`, `v_normal` (vertex and geometry).

**Naming.** Prefix everything you declare in GLSL (`u_myplugin_…`, `mypluginContour()`): snippets of several modules share the same file.

## Template contract

The contract between modules and templates is the set of placeholders plus the names readable and writable at each one. A module writes against the standard templates (`main.*.glsl`); a template that wants modules provides the same placeholders and names. Nobody else needs to know anything: `ShaderModuleRegistry::isCompatible()` checks each module against each template set (see Module compatibility).

**Vertex stage** (`main.vs.glsl`)

| Placeholder | Runs | Available there |
| --- | --- | --- |
| `Uniforms`, `Functions` | global scope | built-ins (`gl_Vertex`, `gl_Normal`, `gl_Color`, `gl_MultiTexCoord*`, matrices, `gl_LightSource`), `a_unlit`, clip-plane uniforms, the `VertexData` outputs |
| `Begin` | first line of `main()` | nothing computed yet |
| `Call` | after every output is set, before the clip distances | read/write: `gl_Position`, `v_eyeVertexPosition` (clip distances are computed from it afterwards), `v_normal`, `v_normalFlat`, `v_color`, `v_unlit`, `v_texcoord[0..7]`, `v_directionLight`; local `normal` (vec4, object space, w = 0). normal is an input only: writing it changes nothing. To move a vertex, set gl\_Position and v\_eyeVertexPosition together; to change the normal, set v\_normal and v\_normalFlat |

**Geometry stage** (`main.gs.glsl`, optional: triangles in, triangle strips out)

| Placeholder | Runs | Available there |
| --- | --- | --- |
| `Uniforms`, `Functions` | global scope | `gs_in[3]` (the `VertexData` inputs), `u_paletteTexUnit`, the `VertexData` outputs |
| `Begin` | first line of `main()`, once per input triangle | `gs_in[]`, `gl_in[]` |
| `Call` | inside `moduleEmit()`, once per emitted vertex, just before `EmitVertex()` | read/write: `gl_Position`, `gl_ClipDistance[]`, every `v_*` output, already set for this vertex |

**Fragment stage** (`main.fs.glsl`)

| Placeholder | Runs | Available there |
| --- | --- | --- |
| `Uniforms`, `Functions` | global scope | the `VertexData` inputs, material uniforms (`u_materialAmbient`, `u_materialDiffuse`, `u_materialSpecular`, `u_materialShininess`, `u_normalIsDirection`), `u_lightingEnabled`, `u_flatShading`, `u_hasTexture`, texture samplers |
| `Begin` | first line of `main()`, on every path including the selection pass | inputs and uniforms only: no `color` or `normal` yet (depth peeling writes its default depth here) |
| `Illumination Model Call` | only when lit: `u_lightingEnabled && v_unlit < 0.5` | read/write `vec4 color` (vertex color after textures); read `vec3 normal` (eye space, flat or smooth) |
| `Effect Call` | always (except the selection pass), after the illumination model | read/write `color`; read `normal`; `discard` allowed; `fragColor = color` follows |

**Volume templates** (`volume.vs.glsl`, `volume.fs.glsl`, used by `VObject`). The vertex template has no placeholder, and the fragment template only the four `{Effect …}` ones. At `{Effect Call}`: `color` (accumulated color), `normal` and `v_eyeVertexPosition` (normal and eye position at the first hit), and `PEEL_DEPTH`. So illumination models, and any module with vertex code, are refused for volumes, with no declaration needed.

The contract lives in this section and in the templates, not in the code. A template that provides a placeholder but not every name above is still valid: only the modules that read a missing name fail the compile check, and they are left out for that object.

## Module compatibility

A module is offered for, and used on, an object only if `ShaderModuleRegistry::isCompatible( module, object )` accepts it. Three checks, in order:

1. **Declared restriction** (optional, written by the module author): the object's type, `AObject::objectTypeName( obj->type() )`, must be in `objects=` when given, and must not be in `exclude=`.
2. **Placeholders**: for each stage where the module has code, the object's template must contain the placeholder of every slot the module fills (`{Illumination Model <Slot>}` for an illumination model, `{Effect <Slot>}` for an effect). A stage the object does not have (no geometry shader) is skipped, but the module is refused if the object has none of its stages. A module with no code at all is always accepted.
3. **Compilation**: the module alone, with the object's templates, must compile and link. This catches a module reading a name (e.g. `normal`) that the template does not declare.

Checks 2 and 3 depend only on (module, vertex, geometry, fragment template), and are cached: each combination is compiled once, silently. The cache is emptied when a module is registered, removed or reloaded, and when a template changes, so modules added while Anatomist runs are checked at once. Check 3 needs an OpenGL context: the current one at render time, the windows' shared context from the user interface; with none yet, the module is accepted and checked later.

| Declared | Accepted on |
| --- | --- |
| nothing | every type |
| `objects=A,B` | A and B only |
| `exclude=C` | every type except C |
| both | the types of `objects=` not in `exclude=` |

In a module file, the keys go in the header; quote the value when a name holds a space: `//@module name=myplugin.matte kind=illumination exclude="VObject,TEXTURED SURF."`. In C++, override `objectTypes()` and `excludedObjectTypes()` of `IShaderModule`. Type names are those of `AObject::objectTypeName()`: historical names for base types (`VOLUME`, `SURFACE`, `TEXTURED SURF.`…), the registered name for the others (`VObject`, `ClippedObject`, plugin types). The warning below prints the name of any object's type.

**Where the result is used.**

- Rendering: `RenderContext::programKey()` leaves incompatible modules out of the program key. A module chosen for the object (by a script or a command) is reported once per (object type, module): `Shader module anatomist.lambert ignored on objects of type SURFACE: restricted to other object types (this one is "SURFACE")`. A window module (fog, depth peeling) that does not fit an object is skipped silently.
- Shader tab: only modules compatible with at least one selected object are listed. With a mixed selection, enabling a module applies it only to the objects it fits.

**What a plugin does.**

| The plugin adds | It does | Automatic |
| --- | --- | --- |
| a template | provide the placeholders and the contract names it wants modules to use | every module is checked against it, once |
| a module | code against the contract; declare a restriction only for what compiling cannot see | filtered per object, in rendering and in the Shader tab |
| an object | nothing, if it keeps the standard templates | it gets every module that works on meshes |

Prefer no declaration, then `exclude=`, and keep `objects=` for modules truly specific to one type: a list of allowed types does not know the types added later by other plugins.

## Choosing your integration path

What you have to do depends on how your plugin uses shaders today; every plugin must at least be recompiled, since `anatomist::Module` gained a virtual method.

| Your plugin today | Case | What you do | Depth peeling and clip planes |
| --- | --- | --- | --- |
| Uses no shader | A | Recompile, check the rendering | Automatic |
| Wants another lighting or an extra effect | B | Write a module (C++ or `.glsl` file) | Automatic |
| Has its own `.glsl` files (complete program) | C | Plug them through its `GLComponent` templates | Opaque objects: automatic; transparent ones: follow the contract |
| Creates and binds its program by hand (`glUseProgram`) | D | Move to case C; meanwhile follow two rules | No |
| Used the old `Shader` class | E | Remove those calls, then case B or C | Depends on the case chosen |

To find your case:

```bash
# case E: removed API
grep -rn -E "Shader\.h|setShader|setupShader|setShaderParameters|Shader::" .
# case C or D: own program
grep -rn -E "QOpenGLShaderProgram|glUseProgram|glCreateProgram|\.glsl" .
```

## Declaring and enabling modules

A plugin registers its modules once at load time, then lists, on each of its objects, the module names that object uses.

### Declaring: `Module::shaderModulesDeclaration()`

Every plugin has a class derived from `anatomist::Module`. When the library is loaded, an instance is created and `init()` calls its `…Declaration()` methods in turn (`objectsDeclaration()`, `viewsDeclaration()`…). The new `shaderModulesDeclaration()` is where shader modules are registered; its default implementation does nothing.

```cpp
// myPluginModule.h
class MyPluginModule : public anatomist::Module
{
  // ...
protected:
  void objectsDeclaration() override;        // existing
  void shaderModulesDeclaration() override;  // new
};

// myPluginModule.cc
#include <anatomist/surface/shaderModuleRegistry.h>

void MyPluginModule::shaderModulesDeclaration()
{
  // a C++ module
  anatomist::ShaderModuleRegistry::registerModule(
    carto::rc_ptr<anatomist::IShaderModule>( new ContourEffect ) );
  // .glsl module files stored outside the shaders/modules resource directory
  anatomist::ShaderModuleRegistry::loadModuleFiles( myShaderDirectory );
}
```

- Names are unique: `"<owner>.<module>"`. A name already registered is refused with a message.
- The `anatomist.` prefix and the `Output` phase are reserved to Anatomist.
- `.glsl` module files in the `shaders/modules` resource directories (and their sub-directories) are loaded automatically.

### Enabling: `GLComponent`

Each object holds the names of its modules in its `GLComponent`. The default is `{ shadermodules::BlinnPhong }`.

```cpp
glAPI()->addShaderModule( "myplugin.contour" );
glAPI()->setShaderModules( { "myplugin.toon", "myplugin.contour" } );  // replace the list
glAPI()->removeShaderModule( "myplugin.contour" );
```

- **Nothing to invalidate.** The module list is part of the program key: on the next render, the cache compiles the new combination or reuses one already compiled for another object.
- **Before display.** A change made before the object is shown (e.g. in its constructor) needs nothing more. On an object already displayed, call `obj->setChanged(); obj->notifyObservers();` to trigger a repaint.
- **Never add depth peeling** to this list: the window adds it when it is enabled.
- **Unknown names** are ignored, with one warning per name.

## Case B — another lighting or an extra effect

You write only the GLSL that changes; your objects keep the rest of the pipeline (textures, clip planes, selection, depth peeling). A module can be a C++ class or a `.glsl` file, and either can declare parameters.

### As a C++ class

```cpp
class ContourEffect : public anatomist::IShaderModule
{
public:
  std::string name() const override { return "myplugin.contour"; }
  ShaderKind kind() const override { return ShaderKind::Effect; }
  EffectPhase phase() const override { return EffectPhase::Color; }

  std::vector<ShaderParameter> parameters() const override
  {
    ShaderParameter width;
    width.name = "width";
    width.type = ShaderParameter::Float;
    width.defaultValue = { 1.f };
    width.minimum = 0.f;
    width.maximum = 10.f;
    width.label = "Width";
    return { width };   // uniform u_myplugin_contour_width, declared by Anatomist
  }

  std::string snippet( ShaderStage stage, ShaderSlot slot ) const override
  {
    if( stage != ShaderStage::Fragment )
      return "";
    switch( slot )
    {
      case ShaderSlot::Functions:
        return "vec4 mypluginContour( vec4 c ) { /* uses u_myplugin_contour_width */ return c; }";
      case ShaderSlot::Call:
        return "color = mypluginContour( color );";
      default:
        return "";
    }
  }

  // uniforms that are not parameters (computed values...) go here
  void setupObjectUniforms( QOpenGLShaderProgram &, anatomist::GLComponent & ) const override {}
  void setupSceneUniforms( QOpenGLShaderProgram &, anatomist::GLWidgetManager & ) const override {}
};
```

- **Fragment only?** You may implement `getUniformDeclarations()`, `getFunctionImplementation()` and `getFunctionCall()` instead of `snippet()`: the default `snippet()` places them in the fragment shader.
- **Moving vertices.** A vertex `Call` snippet that moves vertices must update `gl_Position` and `v_eyeVertexPosition`: clip distances are computed afterwards from `v_eyeVertexPosition`. In the geometry shader they are already copied when your `Call` runs, so move vertices in the vertex shader. The geometry shader is only used by some objects (palette zones).

### As a `.glsl` file, without C++

```glsl
//@module name=myplugin.contour kind=effect phase=color
//@param width float 1.0 0.0 10.0 "Width"

//@fragment functions
vec4 mypluginContour( vec4 c ) { /* uses u_myplugin_contour_width */ return c; }

//@fragment call
color = mypluginContour( color );
```

- **Header** `//@module` first: `name` and `kind` (`illumination` or `effect`) required, `phase` (`discard`, `color`, `atmosphere`) optional, `color` by default. Optional objects= and exclude= restrict the object types (see Module compatibility).
- **Sections** `//@<stage> <slot>`, with stage `vertex`, `geometry` or `fragment` and slot `uniforms`, `functions`, `begin` or `call`. A repeated section is concatenated. Outside sections, only blank lines and `//` comments are allowed.
- **Location**: the `shaders/modules` resource directory (loaded automatically), or any directory passed to `ShaderModuleRegistry::loadModuleFiles()`.
- **Errors**: a malformed file is skipped with a message giving the file, the line and the reason.

### Parameters

A parameter is a value the module exposes; Anatomist stores it per object, declares its uniform and sets it before each draw, with no recompilation.

- **Declaration**: `parameters()` in C++, or `//@param <name> <type> <default...> [<min> <max>] ["label"]` in a file.
- **Types**: `float`, `int`, `bool`, `vec2`, `vec3`, `vec4`, `color` (RGBA in \[0, 1\]). The default has one value per component.
- **Uniform name**: `u_<module>_<param>`, every character other than a letter or digit becoming `_`: `u_myplugin_contour_width`. **Do not declare it**: Anatomist does, in every stage where the module has code.
- **Per-object value**: `glAPI()->setShaderParameter( "myplugin.contour", "width", { 2.f } )`; `resetShaderParameter()` goes back to the default; `shaderParameter()` reads the value in use.
- **Overriding**: parameter uniforms are set before `setupObjectUniforms()`, which may still change them.
- **Not saved yet**: values live for the session and are lost when the object is reloaded.

## Case C — a complete program of your own

Your object provides its own templates; Anatomist compiles them with its builder, caches them and binds them itself, as it does for `VObject` (volume raymarching), the reference example.

### 1. Point to your files

Your object's `GLComponent` subclass overrides three methods:

```cpp
std::string glVertexShaderTemplate() const override   { return "myplugin.vs.glsl"; }
std::string glFragmentShaderTemplate() const override { return "myplugin.fs.glsl"; }
std::string glGeometryShaderTemplate() const override { return ""; }  // empty: no gs
```

- A plain name is looked up in the `shaders/templates` resource directories; an absolute path is used as is.
- **GLSL version.** A file that starts with its own `#version` line (comments may precede it) keeps it; otherwise the builder adds `#version 420 compatibility`. Version 330 or later is needed for depth peeling (step 4).

### 2. Choose the module list

```cpp
glAPI()->setShaderModules( {} );                             // no module
glAPI()->setShaderModules( { "myplugin.raycastUniforms" } ); // a module that only sets your uniforms
```

Generic uniforms (textures, clip planes, material, draw index; see Uniforms available to every module) are set in every case. Your own uniforms are set by a module without GLSL that only implements `setupObjectUniforms()`, or by declaring them as parameters of that module: its parameters are then set automatically, but declared nowhere, since it has no code; your templates declare them.

### 3. Follow the pipeline rules

- **Clip planes.** Anatomist enables `GL_CLIP_DISTANCE0` to `7` for all objects, so your vertex (or geometry) shader must write all 8 `gl_ClipDistance`; otherwise parts of the object may vanish at random. Reuse the code of `main.vs.glsl` and its uniforms `u_activeClipPlanes`, `u_clipPlane0`, `u_clipPlane1`, `u_nbObjectClipPlanes`, `u_objectClipPlanes[6]`. Write `1.0` for a plane you ignore.
- **Fragment output.** Declare `layout(location = 0) out vec4 fragColor;` and do not use `gl_FragColor`: during depth peeling, output `location = 1` is reserved to Anatomist.
- **Geometry shader.** If you have one, copy `gl_PrimitiveID = gl_PrimitiveIDIn;` before each `EmitVertex()`.
- **Shared stage interface.** If you replace only some stages and keep Anatomist's others (your vertex shader with `main.fs.glsl`, say), your `VertexData` block must match ours member for member, including `flat float v_unlit;` (write `v_unlit = a_unlit;` or `0.0`); otherwise the link fails.
- **Reserved resources.** Leave attribute location 6, texture units 46–47 and fragment output location 1 to Anatomist (see Legacy OpenGL state, lighting and reserved resources).
- **Placeholders only where they go.** The builder replaces `{Effect …}` and `{Illumination Model …}` everywhere in the file, comments included: never write a placeholder anywhere else, not even in a comment.

### 4. The depth peeling contract

Opaque objects drawn with your program are already composited correctly. For transparent objects, your fragment shader must host the depth peeling code through four placeholders and work in a `vec4 color` variable:

```glsl
{Effect Uniforms}
layout(location = 0) out vec4 fragColor;
{Effect Functions}

void main()
{
  {Effect Begin}          // first statement, before any return

  vec4 color = ...;       // your computation

  {Effect Call}           // after the final color is computed
  fragColor = color;
}
```

Without these placeholders, a transparent object is drawn in every layer and looks too opaque.

**Computed depth (raymarching).** If your shader computes its own fragment depth, pass it to depth peeling by defining `PEEL_DEPTH` before `{Effect Call}`, as a window-space depth in \[0, 1\] like `gl_FragCoord.z`. Otherwise depth peeling uses `gl_FragCoord.z`, the depth of the drawn geometry (the bounding box, for raymarching).

```glsl
  float rayDepth = ...;      // depth of the point hit by the ray
  #define PEEL_DEPTH rayDepth
  {Effect Call}
```

`volume.fs.glsl` (the `VObject` volume rendering) is the reference implementation: it discards empty rays (otherwise the proxy box hides what is behind it and uses a depth peeling layer), writes the depth of its first visible sample through `PEEL_DEPTH`, and defines as globals the template variables effects read (`v_eyeVertexPosition`, `normal`), filled before `{Effect Call}`, so that fog and other effects apply to volumes.

## Cases A, D and E

### Case A — no shader

Your objects are drawn by the default program (`main.*.glsl` templates and Blinn-Phong), with depth peeling and clip planes: recompiling is enough.

Check the rendering by eye: OpenGL state set inside your display lists is not necessarily honored by the shaders, which read what Anatomist passes as uniforms (`Material`, textures, light 0). Lighting, colour and transparency have exact replacements: see Legacy OpenGL state, lighting and reserved resources. Other state (`glTexEnv`, `glLineStipple`, `glFog`…) is ignored.

```bash
grep -rn -E "glDisable\(GL_LIGHTING|glTexEnv|glLineStipple|glFog" .
```

### Case D — program created and bound by hand

If your code creates a `QOpenGLShaderProgram` (or calls `glCreateProgram`) and binds it with `glUseProgram` while drawing, it can keep working, but outside the pipeline: no depth peeling and none of Anatomist's uniforms. **Moving to case C is recommended**; it mostly relocates existing code. Meanwhile, two rules avoid breaking other objects:

1. **Restore the previous program, not 0.** Anatomist binds a program once for a whole group of objects; a `glUseProgram(0)` at the end of your draw leaves the next objects of the group without any shader, silently.

   ```cpp
   GLint previous = 0;
   glGetIntegerv( GL_CURRENT_PROGRAM, &previous );
   myProgram->bind();
   // ... draw
   glUseProgram( previous );
   ```
2. **Write all 8 `gl_ClipDistance`** in your vertex shader (`1.0` if you ignore clipping): they are enabled for all objects.

Create your program in the shared context (`GLWidgetManager::sharedWidget()`), otherwise it is valid in one window only.

### Case E — the removed `Shader` class

The `Shader` class (`Shader.h`) and its API are gone: `setShader()`, `removeShader()`, `setupShader()`, `getShader()`, `setShaderParameters()`, `Shader::isSupported()`…

| Old usage | Now |
| --- | --- |
| Enable shaders on an object | Nothing to do: always on |
| Override `setShaderParameters()` | Remove it; declare parameters or use `setupObjectUniforms()` of a module (case B or C) |
| Choose a lighting model | Illumination module (case B) |
| Color by normals | `Material` property (“Color normals” box in the Rendering window) |
| Flat shading | 3D window setting |
| `Shader::isSupported()` | Remove: OpenGL 4.2 is required |

## Modules shipped with Anatomist

Anatomist provides six modules; all but two are `.glsl` files in `shaders/modules/anatomist/`, so they double as examples for plugin authors.

| Module | Kind, phase | Form | Parameters | Use |
| --- | --- | --- | --- | --- |
| `anatomist.blinnPhong` | Illumination | C++ | (material) | Default model: diffuse plus specular highlight. Lines with `NormalIsDirection` are lit as tubes. |
| `anatomist.lambert` | Illumination | `.glsl` | none | Diffuse only, matte: colour maps are never washed out by a highlight. Same light, material and line handling as Blinn-Phong. |
| `anatomist.backFace` | Effect, Color | `.glsl` | `color`, `shading` | Paints back faces in one colour, so the inside of a surface cut by a clip plane stands out. Needs face culling off in the material. |
| `anatomist.fresnel` | Effect, Color | `.glsl` | `center`, `edge`, `power` | "X-ray" transparency: transparent where the surface faces the viewer, opaque at its silhouette. Best with depth peeling on. |
| `anatomist.fog` | Effect, Atmosphere | `.glsl` | `density`, `color` | Window effect, toggled by the fog button; colour follows the background. |
| `anatomist.depthPeeling` | Effect, Output | C++ | none | Window effect, toggled by the depth peeling button. |

The `test.*` modules (tint, inflate, shrink, toon, stripes, rim, depthfog, wobble, filetint) are test code, not part of this list. Still to consider: isolines on texture values, and screen-space effects (Eye-Dome Lighting, SSAO) that need a post-processing pass the module system does not provide.

## Uniforms available to every module

A module reads these uniforms directly: the templates declare them and Anatomist sends them for every object. **Never redeclare them** in a module, C++ or `.glsl`: GLSL refuses a second declaration and the program fails to compile, naming the module.

| Uniform | GLSL type | Declared in | Sent by |
| --- | --- | --- | --- |
| `u_materialAmbient`, `u_materialDiffuse`, `u_materialSpecular` | `vec4` | `main.fs.glsl` | `GLObjectUniforms::updateMaterialUniforms()`; without material: white, white, black |
| `u_materialShininess` | `float` | `main.fs.glsl` | same; 20 without material |
| `u_normalIsDirection` | `bool` | `main.fs.glsl` | same, from `Material::NormalIsDirection` |
| `u_lightingEnabled`, `u_colorNormals` | `bool` | `main.fs.glsl` | `GLObjectUniforms`, from the material render properties |
| `u_hasTexture`, `u_texture1D/2D/3D[]`, `u_nbTexture1D/2D/3D`, `u_textureDim[]`, `u_texEnvMode[]` | samplers, `int` | `main.fs.glsl` | `GLObjectUniforms`, from the object textures |
| `u_isSelectionPass`, `u_flatShading`, `u_isOutlinedRendering` | `bool` | `main.fs.glsl` | `GLSceneUniforms`, from the window |
| `u_activeClipPlanes`, `u_clipPlane0/1`, `u_nbObjectClipPlanes`, `u_objectClipPlanes[]` | `int`, `vec4` | `main.vs.glsl` | `GLSceneUniforms` (window planes), `GLObjectUniforms` (object planes) |
| `u_drawIndex` | `int` | depth peeling module | `GLObjectUniforms` |
| `u_<module>_<parameter>` | from the parameter | the builder, automatically | `GLSceneUniforms` (window values), then `GLObjectUniforms` (object values) |

The lights come from the OpenGL compatibility built-ins (`gl_LightSource[0]`, `gl_LightModel`), which every stage can read without declaring them. A vertex or geometry module that needs a fragment-only uniform (the material, for instance) declares it in its own stage: each stage is a separate compilation unit, so there is no conflict.

A value that has to be **computed** from the object (a bounding box, a statistic, a matrix) still needs C++: `setupObjectUniforms()` in a C++ module, or `GLComponent::updateObjectUniforms( shader, viewState )` in the object class. That hook is called once per object at each draw, with its program bound, and receives the view it is drawn in (window, slice, time), so data that depends on the window is possible; the old overload without `ViewState` is still called by default. `test_toon.glsl` is the reference for a file illumination model reading the material.

## Legacy OpenGL state, lighting and reserved resources

Objects that draw with classic OpenGL calls (case A) work unchanged, but fixed-function state no longer decides lighting, colour or transparency. Each has a replacement.

| Old OpenGL code | Anatomist 7 | Scope |
| --- | --- | --- |
| `glEnable/glDisable(GL_LIGHTING)`, `GL_LIGHT0` | Material property `RenderLighting` (-1 default and 1: lit, 0: unlit) | whole object, set by the user or the object |
| `glDisable(GL_LIGHTING)` around part of a drawing | `glVertexAttrib1f( anatomist::shaderattributes::Unlit, 1.f )` before, `0.f` after; compiled into display lists | part of an object |
| `glColorMaterial`, `GL_COLOR_MATERIAL` | `glColor` gives the base (diffuse) colour; ambient, specular and shininess come from the `Material` | whole object |
| `glMaterial*` | `Material` (`SetDiffuse`, `SetSpecular`, `SetShininess`…), sent as `u_material*` | whole object |
| Alpha of `glColor4f` | Transparency is decided by `AObject::isTransparent()`: material opacity below 1 (`Material::IsBlended()`) or a transparent palette. An alpha in `glColor` alone is drawn, but the object is not sorted as transparent | whole object |

Lit only if both allow it: the material (`u_lightingEnabled`) and the drawing code (`a_unlit`). Normals use `gl_NormalMatrix`, so non-uniform scaling (`glScaled`) is lit correctly. Anatomist resets `a_unlit` to 0 before each object.

```cpp
// bounding box lines inside a lit object
glVertexAttrib1f( anatomist::shaderattributes::Unlit, 1.f );
glBegin( GL_LINES );
// ...
glEnd();
glVertexAttrib1f( anatomist::shaderattributes::Unlit, 0.f );
```

**Reserved resources**, the same in every program Anatomist builds:

| Resource | Use | Constant |
| --- | --- | --- |
| Vertex attribute location 6 | `a_unlit` | `shaderattributes::Unlit` |
| Texture units of the object textures, plus the next 3 | object textures and unused sampler placeholders | — |
| Texture units 16–45 | free for plugins, handed out per object by `textureunits::allocate()` (see Plugin textures) | `textureunits::FirstPlugin`, `LastPlugin` |
| Texture units 46–47 | depth peeling (key, previous depth) | `textureunits::DepthPeeling` |
| Fragment output location 1 | depth peeling key | — |

Attribute locations 0–5 and 8–15 alias the classic attributes (`gl_Vertex`, `gl_Normal`, `gl_Color`, `gl_MultiTexCoordN`) on some drivers; 7 is the only other free one.

### Plugin textures

A texture unit only matters during one draw, so plugins on different objects can use the same unit. They clash only on **the same object**: two modules, or a module and the object's hook, binding a texture for the same draw. Ask Anatomist for a unit instead of picking one:

```cpp
int unit = anatomist::textureunits::allocate();   // 16 to 45, -1 if none left
if( unit >= 0 )
{
  glActiveTexture( GL_TEXTURE0 + unit );
  glBindTexture( GL_TEXTURE_3D, myTexture );
  glActiveTexture( GL_TEXTURE0 );
  program.setUniformValue( "u_myplugin_data", unit );
}
```

- Call it in `IShaderModule::setupObjectUniforms()` or `GLComponent::updateObjectUniforms()`, at every draw.
- A unit is valid for the current object only: never keep it. Anatomist resets the allocation before each object.
- If the range is used up, `allocate()` returns -1 and prints a warning once, rather than reusing a unit silently.

The generic part of the object uniforms (textures, clip planes, material, draw index, the object hook) is sent once per object, by its first `GLObjectUniforms`; the following ones, one per module, only send their module parameters and `setupObjectUniforms()`.

## Window effects

A window keeps its own list of effect modules, added to the modules of every object it draws. Depth peeling and fog use it; their existing toolbar buttons only add or remove the module.

| Module | Kind | Phase | Added by |
| --- | --- | --- | --- |
| `anatomist.depthPeeling` | C++ | Output (900) | `GLWidgetManager::setUseDepthPeeling()` |
| `anatomist.fog` | `.glsl` file (`shaders/modules/anatomist/fog.glsl`) | Atmosphere (300) | `AWindow3D::setFog()` |

The API is on `GLWidgetManager`:

```cpp
const std::set<std::string> & windowShaderModules() const;
void addWindowShaderModule( const std::string & name );
void removeWindowShaderModule( const std::string & name );
std::vector<float> windowShaderParameter( const std::string & module,
                                          const std::string & param ) const;
void setWindowShaderParameter( const std::string & module,
                               const std::string & param,
                               const std::vector<float> & values );
```

- **Program key.** `RenderContext::programKey()` merges the window modules with the object modules, so objects in a foggy window get their own cached program.
- **Parameters.** Window values are sent first by `GLSceneUniforms`; if the object itself carries the module, its own values override them. The window sets the fog color to the background color at each refresh.
- **Order.** The usual phase rule applies: fog (Atmosphere) now runs before depth peeling (Output), which was not the case when fog was hard-coded in the template.
- **Plugins.** A plugin effect works as a window effect without any change: calling `addWindowShaderModule("myplugin.outline")` is enough.
- **Limit.** A window-only effect is not offered per object: the object Shader tab hides it. A `.glsl` file declares it with `scope=window` in its `//@module` header; a C++ module overrides `IShaderModule::windowOnly()`, true by default for Output effects. `anatomist.fog` and `anatomist.depthPeeling` are window-only.

## Changing shaders at run time

### The Shader tab

The Rendering window (`wRendering.cpp`) has a Shader tab that acts on the selected objects:

- **Illumination model**: a combo box listing the registered illumination modules compatible with the selected objects (see Module compatibility).
- **Effects**: one checkbox per registered effect compatible with the selected objects (window-only and Output-phase modules, reserved to Anatomist, are not listed).
- **Parameters**: one collapsible section per active module, with controls generated from its declared parameters: checkbox (bool), spin box (int), slider and spin box (float), color button (color), N spin boxes (vec2/3/4). Sections remember whether they were open, and open automatically when their module is enabled.

Changes are applied live. When the window closes or the selection changes, one `SetShader` command per object is recorded, so the change appears in the history and in saved command scripts. The lists refresh when the registry changes (hot reload, plugin loaded).

### The `SetShader` command

| Parameter | Type | Effect |
| --- | --- | --- |
| `objects` | object ids (required) | Objects to change. For an `MObject`, its children too, recursively. |
| `modules` | string list | Replaces the whole module set. |
| `add_modules` | string list | Adds modules. |
| `remove_modules` | string list | Removes modules. |
| `parameters` | `{ module: { parameter: value } }` | Sets parameter values; a number or a list of numbers; an empty list resets to the default. |

```python
a.execute('SetShader', objects=[mesh],
          add_modules=['myplugin.contour'],
          parameters={'myplugin.contour': {'width': 2.0,
                                           'color': [1, 0, 0, 1]}})
```

The same command is what the Shader tab records, so a session replayed from history gives the same shaders. Parameters are still not saved in `.minf` files (see Status).

## Hot reload

Module files and templates are reloaded as soon as they are saved, without restarting Anatomist. `ShaderModuleRegistry` watches them with a `QFileSystemWatcher`, created once the Qt application exists.

| Change | What happens |
| --- | --- |
| New `.glsl` file in a `shaders/modules` directory | Parsed and registered; it appears in the Shader tab. |
| Module file modified | Parsed again and replaces the previous version under the same name. |
| Module file deleted | Its module is unregistered. |
| Template modified (`main.*.glsl`, or a plugin template from case C) | Watched from the first time the builder reads it; cached programs are recompiled. |

After each change the registry calls `invalidatePrograms()`: it makes the shared GL context current, clears `ShaderProgramCache`, flags every window for refresh and redraws. Editors that save by replacing the file (rename over it) are handled: the path is watched again after each change. Compilation errors are printed in the console, with the generated code marked by `// --- <module>` comments.

A file that no longer parses is ignored and the previous version stays active; the console says why. If the `//@module` header changes the `name`, the old name is unregistered and the new one registered. Only C++ modules need a restart, since their code is compiled in. Plugins and windows can follow registry changes with `addChangeListener()` / `removeChangeListener()`, as the Shader tab does.

## Status

Everything in cases A to E works today; the items marked planned will add a user interface and persistence on top.

| Feature | Status | For plugins |
| --- | --- | --- |
| Named modules, open registry, `shaderModulesDeclaration()` | Available | Cases B, C |
| Snippets in all three stages (vertex, geometry, fragment) | Available | Case B |
| Per-object templates (`gl…ShaderTemplate()`) | Available | Case C |
| `addShaderModule` / `setShaderModules` on `GLComponent` | Available | Cases B, C |
| Own `#version` kept by the builder | Available | Case C |
| Generic uniforms without any module | Available | Case C |
| Material uniforms sent to every program | Available | Any module can read the material |
| `PEEL_DEPTH` for computed depth | Available | Raymarching |
| Module files (`.glsl`, no C++) | Available | Case B |
| Declared parameters, automatic uniforms | Available, not saved | Cases B, C |
| `SetShader` command (modules and parameters, scripts, history) | Available | Changes from Python and scripts |
| Shader tab in the Rendering window (generated parameter controls) | Available | User-adjustable settings |
| Changes propagated to `MObject` children | Available | Composite objects |
| Hot reload of module files and templates | Available | Faster shader development |
| Window effect list (depth peeling, fog as `anatomist.fog`) | Available | A plugin effect can apply to a whole window |
| Window-only modules (scope=window, hidden from the object Shader tab) | Available | Cleaner effect list |
| Per-part lighting switch (a\_unlit, attribute location 6) | Available | Replaces glDisable(GL\_LIGHTING) inside display lists |
| Reserved texture units (plugins 16–45, depth peeling 46–47) | Available | Plugin textures without sampler conflicts |
| Normals with gl\_NormalMatrix | Available | Correct lighting under non-uniform scaling |
| Texture units handed out per object (textureunits::allocate()) | Available | Several plugins with textures on one object |
| ViewState passed to updateObjectUniforms() | Available | Per-window data from the object hook |
| Volume rendering follows the case C contract | Available | Reference for raymarching plugins |
| Module compatibility per object (objects= / exclude=, placeholder and compile checks) | Available | Only usable modules offered; new objects and modules fit in automatically |
| Saving modules and parameters in `.minf` | To decide | File format commitment |
| Python bindings (`.sip`) | To do | Python plugins |

A tested example of modules is available in `testShaderModules.h` (fragment tint, vertex inflate, geometry shrink) and `test_filetint.glsl` (file module with parameters), plus the file modules `test_toon.glsl` (illumination reading the material), `test_stripes.glsl`, `test_rim.glsl`, `test_depthfog.glsl` and `test_wobble.glsl` (one effect per phase and a vertex effect). They are test code, to remove before release.
