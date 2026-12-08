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


#ifndef DYNAMIC_SHADER_BUILDER_H
#define DYNAMIC_SHADER_BUILDER_H

#include <string>
#include <vector>
#include <QOpenGLShaderProgram>

#include <anatomist/surface/IShaderModule.h>
#include <cartobase/smart/rcptr.h>

namespace anatomist
{
  /**
  * @class dynamicShaderBuilder
  * @brief Dynamically builds and compiles OpenGL shader programs.
  *
  * The builder assembles shader programs from shader templates and shader
  * modules (IShaderModule) at runtime:
  * - the modules are sorted: at most one illumination model, then the
  *   effects in EffectPhase order, then by name,
  * - for each stage (vertex, geometry, fragment), the template is read from
  *   the \c shaders/templates resource directories, and its placeholders
  *   are replaced by the module snippets of that stage,
  * - the stages are compiled and linked.
  *
  * Supported placeholders, in every stage template:
  * - `{Illumination Model Uniforms}`, `{Effect Uniforms}`
  * - `{Illumination Model Functions}`, `{Effect Functions}`
  * - `{Illumination Model Begin}`, `{Effect Begin}`
  * - `{Illumination Model Call}`, `{Effect Call}`
  *
  * A template without some placeholders is valid: the matching snippets
  * are simply not inserted.
  */
  class dynamicShaderBuilder
  {
    public:
      dynamicShaderBuilder();

      /**
      * @brief Sets the GLSL version to be used in the generated shader.
      * @param version GLSL version number (e.g., 420 for "#version 420 compatibility").
      */
      void setGLSLVersion( int version );

      /**
      * @brief Reads a shader template and adds the GLSL version header.
      *
      * The header "#version <N> compatibility" (see setGLSLVersion()) is
      * added only if the file does not declare its own version: a file
      * starting with a #version directive (possibly after comments) is
      * kept as is. A warning is printed if such a file declares a version
      * below 330 and contains \c {Effect …} placeholders, which the depth
      * peeling snippets need.
      *
      * The file is looked up in every \c shaders/templates resource
      * directory (Anatomist and plugins), in search order. An absolute path
      * is used as is.
      *
      * @param fileName Template file name (e.g. "main.fs.glsl"), or absolute path.
      * @return The shader source with the version header, or an empty
      *         string if the file was not found or could not be read.
      */
      std::string readShaderFile( const std::string & fileName ) const;

      /**
      * @brief Replaces the placeholders of a template by module snippets.
      *
      * Uses the modules set by setIlluminationModel() / addEffect(), or
      * by initShader().
      *
      * @param templateSource Template source code.
      * @param stage Stage of the template: selects the module snippets.
      * @return The complete GLSL source of that stage.
      */
      std::string generateShaderSource( const std::string & templateSource,
                                        ShaderStage stage ) const;

      /**
      * @brief Creates and compiles a shader program from shader modules.
      *
      * @param shaderModules Modules of the program (order does not matter).
      * @param vsTemplate Vertex shader template file name.
      * @param fsTemplate Fragment shader template file name.
      * @param gsTemplate Geometry shader template file name; empty: no
      *        geometry shader.
      * @return The linked program, or null on any error (unreadable
      *         template, several illumination models, compile or link
      *         error). Errors are printed with the names of the modules.
      */
      carto::rc_ptr<QOpenGLShaderProgram> initShader(
        const std::vector<carto::rc_ptr<IShaderModule> > & shaderModules,
        const std::string & vsTemplate = "main.vs.glsl",
        const std::string & fsTemplate = "main.fs.glsl",
        const std::string & gsTemplate = "" );

      /**
      * @brief Initializes the shader program used for depth-peeling blending.
      * @return A rc_ptr pointer to the compiled QOpenGLShaderProgram, or null on error.
      *
      * Loads the blending vertex and fragment shaders (`blend.vs.glsl` and `blend.fs.glsl`),
      * compiles them, and links the resulting program.
      */
      carto::rc_ptr<QOpenGLShaderProgram> initBlendingShader();

      /**
      * @brief Sets the illumination model (null: none).
      */
      void setIlluminationModel( carto::rc_ptr<IShaderModule> model );

      /**
      * @brief Adds an effect. Effects are sorted by initShader(), not when
      *        added one by one.
      */
      void addEffect( carto::rc_ptr<IShaderModule> effect );

      /**
      * @brief Sorts modules into an illumination model and ordered effects,
      *        and sets them as the builder modules.
      * @return False if several illumination models are given.
      */
      bool setModules(
        const std::vector<carto::rc_ptr<IShaderModule> > & shaderModules );

      /**
      * \brief Checks that the templates of an object have a place for
      *        the code of a module (no compilation).
      *
      * \details
      * For each stage where the module has code:
      * - a stage the object does not have (empty \p gsTemplate) is skipped:
      *   e.g. the geometry code that passes a varying through,
      * - otherwise the template must contain the placeholder of every slot
      *   the module fills: \c {Illumination Model <Slot>} for an
      *   illumination model, \c {Effect <Slot>} for an effect.
      * The module is refused if none of its stages exists in the object.
      * A module without any code (it only sets uniforms of the object's own
      * templates) always fits.
      *
      * \param reason Set to the reason of a refusal, if not null.
      */
      bool canInject( const IShaderModule & module,
                      const std::string & vsTemplate,
                      const std::string & fsTemplate,
                      const std::string & gsTemplate,
                      std::string * reason = nullptr ) const;

      /**
      * \brief Builds a program like initShader(), without printing errors,
      *        and only says whether it compiles and links.
      *
      * Needs a current OpenGL context. The program is deleted at once.
      *
      * \param error Set to the first lines of the compiler log on failure,
      *        if not null.
      */
      bool compiles(
        const std::vector<carto::rc_ptr<IShaderModule> > & shaderModules,
        const std::string & vsTemplate, const std::string & fsTemplate,
        const std::string & gsTemplate, std::string * error = nullptr );

    private:
      void resetBuildState();
      /// Names of the current modules, for error messages.
      std::string moduleList() const;
      /// Compiles one stage; prints errors. Returns false on failure.
      bool addStage( QOpenGLShaderProgram & program,
                     QOpenGLShader::ShaderType type,
                     const std::string & templateName, ShaderStage stage );

      carto::rc_ptr<IShaderModule> m_illuminationModel;
      std::vector<carto::rc_ptr<IShaderModule> > m_effects;
      int m_GLSLversion;
      std::string m_anatomistVersion;
      /// set by compiles(): errors go to m_lastError instead of std::cerr
      bool m_quiet = false;
      std::string m_lastError;
  };
}

#endif // DYNAMIC_SHADER_BUILDER_H
