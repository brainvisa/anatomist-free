#ifndef ANATOMIST_SURFACE_GLSLFILEMODULE_H
#define ANATOMIST_SURFACE_GLSLFILEMODULE_H

#include <anatomist/surface/IShaderModule.h>
#include <cartobase/smart/rcptr.h>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace anatomist
{
  /**
  * \class GlslFileModule
  * \brief Shader module read from a sectioned .glsl file, without C++.
  *
  * \details
  * The file starts with a header directive, then holds sections, each
  * introduced by a \c //@<stage> <slot> directive and running until the
  * next directive:
  * \code
  * //@module name=monplugin.contour kind=effect phase=color
  *
  * //@fragment uniforms
  * uniform float u_monplugin_contour_width;
  *
  * //@fragment functions
  * vec4 monpluginContour( vec4 c ) { ... }
  *
  * //@fragment call
  * color = monpluginContour( color );
  * \endcode
  *
  * Header keys:
  * - \c name (required): unique module name, "<owner>.<module>",
  * - \c kind (required): \c illumination or \c effect,
  * - \c phase (effects only, default \c color): \c discard, \c color or
  *   \c atmosphere. \c output is reserved to Anatomist.
  * - \c scope (effects only, default \c object): \c window for an effect
  *   meant for a whole window only (see IShaderModule::windowOnly()).
  * - \c objects (optional): object types the module is restricted to (see
  *   IShaderModule::objectTypes()), separated by commas. Quote the value
  *   when a name contains a space:
  *   \c objects="SURFACE,TEXTURED SURF.". Without it, the module is
  *   offered to every object whose templates accept it.
  * - \c exclude (optional): object types the module must not be used on
  *   (see IShaderModule::excludedObjectTypes()), same syntax:
  *   \c exclude="VObject,ClippedObject".
  *
  * Parameters (see ShaderParameter), one directive each, after the header:
  * \code
  * //@param <name> <type> <default...> [<min> <max>] ["label"]
  * //@param width float 1.0 0.0 10.0 "Width"
  * //@param tint color 1 0 1 0.5 "Tint color"
  * \endcode
  * Types: \c float, \c int, \c bool, \c vec2, \c vec3, \c vec4,
  * \c color; the default has one value per component (bool: 0 or 1).
  * Their uniforms (e.g. \c u_monplugin_contour_width) are declared by
  * Anatomist: the sections must not declare them.
  *
  * Stages: \c vertex, \c geometry, \c fragment.
  * Slots: \c uniforms, \c functions, \c begin, \c call (see ShaderSlot).
  * A section given twice is concatenated. Lines before the header and
  * plain \c // comments are kept as GLSL code of the current section, or
  * ignored before the first section.
  *
  * Besides its parameters, such a module sets no uniform:
  * setupObjectUniforms() and setupSceneUniforms() do nothing.
  *
  * Files are found by ShaderModuleRegistry in the \c shaders/modules
  * resource directories, or loaded with
  * ShaderModuleRegistry::loadModuleFiles().
  */
  class GlslFileModule : public IShaderModule
  {
  public:
    /**
    * \brief Builds a module from the text of a module file.
    * \param source File contents.
    * \param origin File path, for error messages.
    * \param error Set to the reason of a failure.
    * \return The module, or null on a syntax error.
    */
    static carto::rc_ptr<GlslFileModule> parse( const std::string & source,
                                                const std::string & origin,
                                                std::string & error );

    /**
    * \brief Reads and parses a module file.
    * \return The module, or null (the reason is set in \p error).
    */
    static carto::rc_ptr<GlslFileModule> load( const std::string & path,
                                               std::string & error );

    std::string name() const override { return _name; }
    ShaderKind kind() const override { return _kind; }
    EffectPhase phase() const override { return _phase; }
    bool windowOnly() const override { return _windowOnly; }
    std::string snippet( ShaderStage stage, ShaderSlot slot ) const override;
    std::vector<ShaderParameter> parameters() const override
    { return _parameters; }
    std::vector<std::string> objectTypes() const override
    { return _objectTypes; }
    std::vector<std::string> excludedObjectTypes() const override
    { return _excludedObjectTypes; }

    void setupObjectUniforms( QOpenGLShaderProgram &,
                              GLComponent & ) const override {}
    void setupSceneUniforms( QOpenGLShaderProgram &,
                             GLWidgetManager & ) const override {}

    /// File the module was read from (empty if parsed from a string).
    const std::string & path() const { return _path; }

  private:
    GlslFileModule() = default;

    std::string _name;
    ShaderKind _kind = ShaderKind::Effect;
    EffectPhase _phase = EffectPhase::Color;
    bool _windowOnly = false;
    std::string _path;
    std::map<std::pair<ShaderStage, ShaderSlot>, std::string> _snippets;
    std::vector<ShaderParameter> _parameters;
    std::vector<std::string> _objectTypes;
    std::vector<std::string> _excludedObjectTypes;
  };
}

#endif
