/* This software and supporting documentation are distributed by
 *     CEA/NeuroSpin, Batiment 145,
 *     91191 Gif-sur-Yvette cedex
 *     France
 *
 * This software is governed by the CeCILL-B license under
 * French law and abiding by the rules of distribution of free software.
 * You can  use, modify and/or redistribute the software under the
 * terms of the CeCILL-B license as circulated by CEA, CNRS
 * and INRIA at the following URL "http://www.cecill.info".
 *
 * As a counterpart to the access to the source code and  rights to copy,
 * modify and redistribute granted by the license, users are provided only
 * with a limited warranty  and the software's author,  the holder of the
 * economic rights,  and the successive licensors  have only  limited
 * liability.
 *
 * In this respect, the user's attention is drawn to the risks associated
 * with loading,  using,  modifying and/or developing or reproducing the
 * software by the user in light of its specific status of free software,
 * that may mean  that it is complicated to manipulate,  and  that  also
 * therefore means  that it is reserved for developers  and  experienced
 * professionals having in-depth computer knowledge. Users are therefore
 * encouraged to load and test the software's suitability as regards their
 * requirements in conditions enabling the security of their systems and/or
 * data to be ensured and,  more generally, to use and operate it in the
 * same conditions as regards security.
 *
 * The fact that you are presently reading this means that you have had
 * knowledge of the CeCILL-B license and that you accept its terms.
 */


#ifndef ISHADER_MODULE_H
#define ISHADER_MODULE_H

#include <cctype>
#include <iostream>
#include <string>
#include <vector>
#include <QOpenGLShaderProgram>
#include <cartobase/smart/rcobject.h>
#include <anatomist/surface/shaderTypes.h>
#include <cartobase/object/object.h>


namespace anatomist
{
  class GLComponent;
  class GLWidgetManager;

  /**
  * \struct ShaderParameter
  * \brief A user-adjustable value of a shader module.
  *
  * \details
  * A module lists its parameters in IShaderModule::parameters(). Anatomist
  * then, for each object using the module:
  * - stores the value of each parameter in the object GLComponent
  *   (GLComponent::setShaderParameter()), starting from \c defaultValue,
  * - declares the matching uniform in the shaders: its name is given by
  *   uniformName(), e.g. \c u_monplugin_contour_width for the parameter
  *   \c width of the module \c monplugin.contour. The module must not
  *   declare it itself,
  * - sets the uniform before drawing the object.
  *
  * Values are stored as floats: one per component (1 for Float, Int and
  * Bool, 2 to 4 for vectors and colors).
  */
  struct ShaderParameter
  {
    enum Type
    {
      Float,
      Int,
      Bool,
      Vec2,
      Vec3,
      Vec4,
      Color   ///< RGBA, components in [0, 1] (vec4 in GLSL)
    };

    std::string name;                ///< GLSL identifier part: letters, digits, _
    Type type = Float;
    std::vector<float> defaultValue; ///< one value per component
    float minimum = 0.f;             ///< for user interfaces (sliders)
    float maximum = 1.f;
    std::string label;               ///< for user interfaces; name if empty

    /// Number of components of a type.
    static unsigned components( Type t )
    {
      switch( t )
      {
        case Vec2:  return 2;
        case Vec3:  return 3;
        case Vec4:
        case Color: return 4;
        default:    return 1;
      }
    }

    /// GLSL type of a parameter type.
    static const char * glslType( Type t )
    {
      switch( t )
      {
        case Float: return "float";
        case Int:   return "int";
        case Bool:  return "bool";
        case Vec2:  return "vec2";
        case Vec3:  return "vec3";
        default:    return "vec4";
      }
    }

    /** Uniform name of a parameter of a module:
        "u_" + module name + "_" + parameter name, every character that is
        not a letter or a digit being replaced by '_'. */
    static std::string uniformName( const std::string & module,
                                    const std::string & parameter )
    {
      std::string n = "u_" + module + "_" + parameter;
      for( char & c : n )
        if( !std::isalnum( static_cast<unsigned char>( c ) ) )
          c = '_';
      return n;
    }

    bool operator == ( const ShaderParameter & other ) const
    {
      return type == other.type
        && minimum == other.minimum
        && maximum == other.maximum
        && name == other.name
        && label == other.label
        && defaultValue == other.defaultValue;
    }
  };

  /**
   * @class IShaderModule
   * @brief Interface for modular shader components used in dynamic shader construction.
   *
   * A module is a named piece of GLSL that dynamicShaderBuilder inserts
   * into the shader templates. It is either an illumination model (at most
   * one per program) or an effect (cumulative, ordered by phase()).
   *
   * Modules are registered in ShaderModuleRegistry under their name(), by
   * Anatomist for its own modules, and by plugins in
   * Module::shaderModulesDeclaration().
   *
   * A module provides its GLSL through snippet(stage, slot), for any of the
   * vertex, geometry and fragment stages. Modules that only touch the
   * fragment shader can instead implement the three historical methods
   * getUniformDeclarations(), getFunctionImplementation() and
   * getFunctionCall(): the default snippet() maps them to the fragment
   * stage.
   *
   * Implementations of this interface can represent illumination models
   * (e.g., Blinn–Phong, Lambertian) or visual effects (e.g., depth peeling,
   * contour, fog).
   */
  class IShaderModule : public carto::RCObject
  {
    public:
      virtual ~IShaderModule() = default;

      /**
      * \brief Unique name of the module, "<owner>.<module>",
      *        e.g. "anatomist.blinnPhong" or "monplugin.contour".
      *
      * Used to request the module from ShaderModuleRegistry, and as part of
      * the program cache key.
      */
      virtual std::string name() const = 0;

      /// Illumination model or effect.
      virtual ShaderKind kind() const = 0;

      /**
      * \brief Place of the effect among the other effects (effects only).
      *
      * Effects are applied in phase order, then by name.
      * EffectPhase::Output is reserved to Anatomist.
      */
      virtual EffectPhase phase() const { return EffectPhase::Color; }

      /**
      * \brief True for an effect meant for a whole window only (fog,
      * depth peeling): added with GLWidgetManager::addWindowShaderModule(),
      * and not offered per object in the Shader tab.
      *
      * Default: true for Output effects, false otherwise.
      */
      virtual bool windowOnly() const
      { return phase() == EffectPhase::Output; }

      /**
      * \brief Object types the module is restricted to.
      *
      * \details
      * Names as returned by AObject::objectTypeName( obj->type() ):
      * historical names for the base types ("VOLUME", "SURFACE",
      * "TEXTURED SURF."...), the registered name for the others
      * ("VObject", "ClippedObject", plugin types...).
      *
      * Empty (default): no restriction. Whatever this returns, Anatomist
      * also checks that the module fits the shader templates of the object
      * (placeholders present, program compiles): see
      * ShaderModuleRegistry::isCompatible(). Declare a restriction only for
      * what those checks cannot see, e.g. a module that compiles everywhere
      * but only makes sense on meshes.
      */
      virtual std::vector<std::string> objectTypes() const
      { return std::vector<std::string>(); }

      /**
      * \brief Object types the module must not be used on (same names as
      *        objectTypes()).
      *
      * The opposite of objectTypes(): every object except these. Both can
      * be given; an object must then be listed by objectTypes() and not by
      * this one. Default: none.
      */
      virtual std::vector<std::string> excludedObjectTypes() const
      { return std::vector<std::string>(); }

      /**
      * \brief User-adjustable values of the module (see ShaderParameter).
      *
      * Their uniforms are declared and set by Anatomist. Default: none.
      */
      virtual std::vector<ShaderParameter> parameters() const
      { return std::vector<ShaderParameter>(); }

      /// Shortcut for kind() == ShaderKind::Illumination.
      bool isIlluminationModel() const
      { return kind() == ShaderKind::Illumination; }

      /// Prints the name of the module (debug).
      void printModule() const { std::cout << name() << std::endl; }

      /**
      * \brief GLSL code to insert in a shader stage, at a given slot.
      *
      * \details
      * The code replaces the \c {Illumination Model <Slot>} placeholder of
      * the stage template for an illumination model, or is appended to the
      * \c {Effect <Slot>} placeholder for an effect. An empty string inserts
      * nothing.
      *
      * The default implementation returns, for the fragment stage only:
      * - Uniforms: getUniformDeclarations(),
      * - Functions: getFunctionImplementation(),
      * - Call: getFunctionCall(),
      * and nothing for Begin and for the other stages. Override it to add
      * code to the vertex or geometry shader, or to use the Begin slot.
      */
      virtual std::string snippet( ShaderStage stage, ShaderSlot slot ) const
      {
        if( stage != ShaderStage::Fragment )
          return std::string();
        switch( slot )
        {
          case ShaderSlot::Uniforms:  return getUniformDeclarations();
          case ShaderSlot::Functions: return getFunctionImplementation();
          case ShaderSlot::Call:      return getFunctionCall();
          default:                    return std::string();
        }
      }

      /**
      * Returns GLSL uniform declarations required by this module
      * (fragment shader). Used by the default snippet().
      *
      * The returned string is expected to be a *raw string literal* (R"(...)" syntax),
      * so it can contain multi-line GLSL code directly.
      * Example:
      * \code
      * return R"(
      * uniform float u_myModule_strength;
      * uniform vec3 u_myModule_color;
      * )";
      * \endcode
      *
      * Do not redeclare the uniforms already declared by the template
      * (main.fs.glsl), such as the material ones (u_materialAmbient,
      * u_materialDiffuse...): GLSL refuses a second declaration.
      *
      * See the implementation of \c BlinnPhongIlluminationModel for reference.
      */
      virtual std::string getUniformDeclarations() const { return std::string(); }

      /**
      * Returns the GLSL function implementation for this module
      * (fragment shader). Used by the default snippet().
      *
      * See \c blinnPhongIlluminationModel.cc for a concrete implementation.
      */
      virtual std::string getFunctionImplementation() const { return std::string(); }

      /**
      * Returns the GLSL code that applies this module to the current color
      * (fragment shader). Used by the default snippet().
      *
      * The snippet is inserted in the fragment shader \c main(), and is
      * expected to *combine its result with the variable* \c color, which
      * carries the current fragment color.
      *
      * Example:
      * \code
      * return R"(
      * vec4 myModuleResult = myModuleFunction(...);
      * color = mix(color, myModuleResult, 0.5);
      * )";
      * \endcode
      */
      virtual std::string getFunctionCall() const { return std::string(); }

      /**
      * Sets per-object uniforms before drawing.
      * This method is typically used to set uniforms such as material properties.
      * Automatically called for each rendered object by \c GLObjectUniforms::callList().
      */
      virtual void setupObjectUniforms( QOpenGLShaderProgram & program,
                                        GLComponent & obj ) const = 0;

      /**
      * Sets scene-level uniforms shared by all objects using the same program.
      *
      * This method is typically used to set lighting or camera-related parameters
      * (for example the viewer position or light direction).
      * Called once per program group, before its first rendered object, by \c GLSceneUniforms::callList().
      */
      virtual void setupSceneUniforms( QOpenGLShaderProgram & program,
                                       GLWidgetManager & scene ) const = 0;
  };
}


namespace carto
{
  DECLARE_GENERIC_OBJECT_TYPE( anatomist::ShaderParameter )
  DECLARE_GENERIC_OBJECT_TYPE( carto::rc_ptr<anatomist::IShaderModule> )
  DECLARE_GENERIC_OBJECT_TYPE(
    std::vector<carto::rc_ptr<anatomist::IShaderModule> > )
  DECLARE_GENERIC_OBJECT_TYPE( std::vector<anatomist::ShaderParameter> )
}

#endif // ISHADER_MODULE_H
