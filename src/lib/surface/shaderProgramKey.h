#ifndef ANATOMIST_SURFACE_SHADERPROGRAMKEY_H
#define ANATOMIST_SURFACE_SHADERPROGRAMKEY_H

#include <anatomist/surface/shaderTypes.h>
#include <set>
#include <string>
#include <tuple>

namespace anatomist
{
  /**
  * \struct ShaderProgramKey
  * \brief Everything that defines a compiled shader program.
  *
  * Two objects with equal keys share the same program
  * (see ShaderProgramCache).
  */
  struct ShaderProgramKey
  {
    /// Rendering family of the objects using the program.
    RenderPipeline pipeline = RenderPipeline::Surface;
    /// Names of the shader modules (see ShaderModuleRegistry).
    std::set<std::string> modules;
    /// Template file names, looked up in shaders/templates.
    std::string vertexTemplate;
    std::string fragmentTemplate;
    /// Empty: no geometry shader.
    std::string geometryTemplate;

    bool operator<( const ShaderProgramKey & other ) const
    {
      return std::tie( pipeline, modules, vertexTemplate, fragmentTemplate,
                       geometryTemplate )
        < std::tie( other.pipeline, other.modules, other.vertexTemplate,
                    other.fragmentTemplate, other.geometryTemplate );
    }
  };
}

#endif
