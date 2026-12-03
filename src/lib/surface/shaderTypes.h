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


#ifndef ANATOMIST_SURFACE_SHADERTYPES_H
#define ANATOMIST_SURFACE_SHADERTYPES_H

/**
* \file shaderTypes.h
* \brief Types and names shared by the shader pipeline.
*
* This header has no dependency, so that it can be included anywhere
* (GLComponent, shader modules, RenderContext) at no cost.
*/

namespace anatomist
{
  /**
  * \brief Names of the shader modules provided by Anatomist itself.
  *
  * \details
  * Modules are identified by name, so that plugins can add their own
  * without modifying Anatomist. Names follow the "<owner>.<module>"
  * convention: Anatomist modules start with "anatomist.", plugin modules
  * with the plugin name (e.g. "monplugin.contour").
  *
  * Use these constants rather than the strings, to catch typos at
  * compile time.
  */
  namespace shadermodules
  {
    constexpr const char * BlinnPhong   = "anatomist.blinnPhong";
    constexpr const char * DepthPeeling = "anatomist.depthPeeling";
    constexpr const char * Fog          = "anatomist.fog";
  }

  /**
  * \namespace shaderattributes
  * \brief Vertex attributes bound to the same location in every program.
  *
  * dynamicShaderBuilder binds them before linking, so a plugin can set them
  * with glVertexAttrib*() inside a display list, whatever the program used
  * when the list is called. Locations 0-5 and 8-15 alias the classic
  * attributes (gl_Vertex, gl_Normal, gl_Color, gl_MultiTexCoordN...) on
  * some drivers: only 6 and 7 are free.
  */
  namespace shaderattributes
  {
    /**
    * \brief "No lighting" flag: 1 disables the illumination model for the
    * vertices that follow, 0 (default) leaves it to the object material.
    *
    * Combined with the material RenderLighting property: lit only if both
    * allow it. Replaces glDisable( GL_LIGHTING ) / glEnable( GL_LIGHTING )
    * around parts of an object (bounding box lines...):
    * \code
    * glVertexAttrib1f( anatomist::shaderattributes::Unlit, 1.f );
    * glBegin( GL_LINES ); ... glEnd();
    * glVertexAttrib1f( anatomist::shaderattributes::Unlit, 0.f );
    * \endcode
    * Anatomist resets it to 0 before each object.
    */
    constexpr unsigned Unlit = 6;
    /// GLSL name of the Unlit attribute (in main.vs.glsl).
    constexpr const char * UnlitName = "a_unlit";
  }

  /**
  * \namespace textureunits
  * \brief Texture units reserved outside the object textures.
  *
  * Object textures take the units of their textures (0, 1, 2...), and
  * GLObjectUniforms points the unused 1D/2D/3D samplers at the next free
  * units. Everything else stays far above, so that two sampler types never
  * share a unit (GL_INVALID_OPERATION at draw time). OpenGL 3.3 guarantees
  * at least 48 units (GL_MAX_COMBINED_TEXTURE_IMAGE_UNITS).
  */
  namespace textureunits
  {
    /// First unit a plugin may use for its own textures (see
    /// GLComponent::updateObjectUniforms()).
    constexpr int FirstPlugin = 16;
    /// Last unit a plugin may use.
    constexpr int LastPlugin  = 45;
    /// Depth peeling: previous depth texture; the key texture is on the
    /// unit just below (GLWidgetManager::depthPeelingKeyUnitTexture()).
    constexpr int DepthPeeling = 47;

    /**
    * \brief Gives a free texture unit in [FirstPlugin, LastPlugin] for the
    * object being drawn, or -1 if none is left (a warning is printed).
    *
    * To call from IShaderModule::setupObjectUniforms() or
    * GLComponent::updateObjectUniforms(), then bind the texture on that
    * unit and send the unit to the sampler:
    * \code
    * int unit = anatomist::textureunits::allocate();
    * if( unit >= 0 )
    * {
    *   glActiveTexture( GL_TEXTURE0 + unit );
    *   glBindTexture( GL_TEXTURE_3D, myTexture );
    *   glActiveTexture( GL_TEXTURE0 );
    *   program.setUniformValue( "u_myplugin_data", unit );
    * }
    * \endcode
    * Two modules (or a module and the object) active on the same object get
    * different units. The allocation is reset by Anatomist before each
    * object: a unit is valid for the current object only, so allocate it at
    * each draw, never keep it.
    */
    int allocate();

    /// Frees every plugin unit. Called by Anatomist before each object
    /// (GLObjectUniforms); plugins do not need to call it.
    void resetAllocation();
  }

  /**
  * \enum ShaderKind
  * \brief Role of a shader module in a program.
  */
  enum class ShaderKind
  {
    Illumination, ///< lighting model; at most one per program
    Effect        ///< cumulative; effects run in EffectPhase order
  };

  /**
  * \enum ShaderStage
  * \brief Shader stage a module snippet is inserted into.
  */
  enum class ShaderStage
  {
    Vertex,
    Geometry,
    Fragment
  };

  /**
  * \enum ShaderSlot
  * \brief Place of a module snippet in a shader template.
  *
  * \details
  * Each slot matches two placeholders in the templates:
  * \c {Illumination Model <Slot>} and \c {Effect <Slot>}.
  * - Uniforms: declarations (uniforms, outputs, defines), at file scope,
  * - Functions: function definitions, at file scope,
  * - Begin: code run first in main(), before any early return,
  * - Call: code applying the module, in main().
  */
  enum class ShaderSlot
  {
    Uniforms,
    Functions,
    Begin,
    Call
  };

  /**
  * \enum EffectPhase
  * \brief Coarse ordering of effects inside main().
  *
  * \details
  * Effects are sorted by phase, then by name. Effects of different phases
  * are therefore always applied in a meaningful order, whatever the order
  * in which plugins were loaded; the name only breaks ties, so that the
  * generated code (and the program cache key) is always the same.
  *
  * Output is reserved to Anatomist (depth peeling): it must see the final
  * fragment color.
  */
  enum class EffectPhase
  {
    Discard    = 100, ///< removes fragments (clipping, masks)
    Color      = 200, ///< changes the color (contour, toon...)
    Atmosphere = 300, ///< depends on depth or scene (fog...)
    Output     = 900  ///< reserved: must run last (depth peeling)
  };

  /**
  * \enum RenderPipeline
  * \brief Rendering family of an object.
  *
  * Objects of different pipelines never share a shader program, even when
  * they use the same shader modules: their shaders work differently (e.g.
  * surface rasterization vs volume raymarching, which handles clip planes
  * in the fragment shader).
  */
  enum class RenderPipeline
  {
    Surface, ///< Rasterized geometry (meshes, lines, points...)
    Volume   ///< Volume raymarching (VObject)
  };
}

#endif
