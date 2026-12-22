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


#ifndef DEPTH_PEELING_EFFECT_H
#define DEPTH_PEELING_EFFECT_H

#include <anatomist/surface/IShaderModule.h>

namespace anatomist
{
  /** Shader module implementing one pass of depth peeling.
  *
  * It runs last (EffectPhase::Output), since it decides on the final
  * fragment alpha. Its Begin snippet writes a default depth, so that every
  * path of main() writes gl_FragDepth, including early returns (selection
  * pass); its Call snippet overwrites it with the depth of the final color.
  *
  * Parameters (window parameters, see GLWidgetManager::windowShaderParameter()):
  * - \c layers (int, 1 to 16, default 8): number of layers. Not a shader
  *   value: GLWidgetManager stores it as nbLayers() and reallocates the
  *   layer textures when it changes.
  * - \c opaqueFirst (bool, default false): opaque fragments are peeled
  *   before transparent ones at equal depth (u_opaqueFirst).
  * Their automatic uniforms (u_anatomist_depthPeeling_...) are declared
  * but unused: the module sets its own uniforms in setupSceneUniforms().
  */
  class DepthPeelingEffect : public IShaderModule
  {
    public:
      DepthPeelingEffect();

      std::string name() const override { return shadermodules::DepthPeeling; }
      ShaderKind kind() const override { return ShaderKind::Effect; }
      EffectPhase phase() const override { return EffectPhase::Output; }
      std::vector<ShaderParameter> parameters() const override;

      std::string snippet( ShaderStage stage, ShaderSlot slot ) const override;

      std::string getUniformDeclarations() const override;
      std::string getFunctionImplementation() const override;
      std::string getFunctionCall() const override;
      void setupObjectUniforms( QOpenGLShaderProgram & program,
                                GLComponent & obj ) const override;
      void setupSceneUniforms( QOpenGLShaderProgram & program,
                               GLWidgetManager & scene ) const override;
  };
}

#endif // DEPTH_PEELING_EFFECT_H
