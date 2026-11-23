#ifndef ANATOMIST_TEST_SHADER_MODULES_H
#define ANATOMIST_TEST_SHADER_MODULES_H

/* Test modules for the plugin shader module system (step 2).
   Not meant to stay: they check that a module declared outside Anatomist
   reaches the fragment shader (TestTintEffect) and the vertex shader
   (TestInflateEffect). */

#include <anatomist/surface/IShaderModule.h>

namespace anatomist
{
  /// Fragment stage, Color phase: mixes the color with a fixed tint.
  class TestTintEffect : public IShaderModule
  {
  public:
    std::string name() const override { return "test.tint"; }
    ShaderKind kind() const override { return ShaderKind::Effect; }
    EffectPhase phase() const override { return EffectPhase::Color; }

    std::string snippet( ShaderStage stage, ShaderSlot slot ) const override
    {
      if( stage != ShaderStage::Fragment )
        return std::string();
      switch( slot )
      {
        case ShaderSlot::Uniforms:
          return "uniform vec4 u_test_tint_color; // rgb + strength in a";
        case ShaderSlot::Functions:
          return R"(
vec4 testTint( vec4 c )
{
  return vec4( mix( c.rgb, u_test_tint_color.rgb, u_test_tint_color.a ), c.a );
}
)";
        case ShaderSlot::Call:
          return "color = testTint( color );";
        default:
          return std::string();
      }
    }

    void setupObjectUniforms( QOpenGLShaderProgram & program,
                              GLComponent & ) const override
    {
      // magenta at 50 %: impossible to miss
      program.setUniformValue( program.uniformLocation( "u_test_tint_color" ),
                               1.f, 0.f, 1.f, 0.5f );
    }

    void setupSceneUniforms( QOpenGLShaderProgram &,
                             GLWidgetManager & ) const override {}
  };


  /// Vertex stage: pushes vertices along their normal ("inflates" meshes).
  class TestInflateEffect : public IShaderModule
  {
  public:
    std::string name() const override { return "test.inflate"; }
    ShaderKind kind() const override { return ShaderKind::Effect; }
    EffectPhase phase() const override { return EffectPhase::Color; }

    std::string snippet( ShaderStage stage, ShaderSlot slot ) const override
    {
      if( stage != ShaderStage::Vertex )
        return std::string();
      switch( slot )
      {
        case ShaderSlot::Uniforms:
          return "uniform float u_test_inflate_distance; // mm";
        case ShaderSlot::Call:
          // recompute the outputs that depend on the position: the clip
          // distances below the Call slot use v_eyeVertexPosition
          return R"(
{
  vec4 inflated = gl_Vertex + vec4( gl_Normal * u_test_inflate_distance, 0.0 );
  gl_Position = gl_ModelViewProjectionMatrix * inflated;
  v_eyeVertexPosition = gl_ModelViewMatrix * inflated;
}
)";
        default:
          return std::string();
      }
    }

    void setupObjectUniforms( QOpenGLShaderProgram & program,
                              GLComponent & ) const override
    {
      program.setUniformValue(
        program.uniformLocation( "u_test_inflate_distance" ), 2.f );
    }

    void setupSceneUniforms( QOpenGLShaderProgram &,
                             GLWidgetManager & ) const override {}
  };

  /// Geometry stage: shrinks each triangle toward its center (visible gaps).
  /// Only objects drawn with a geometry shader are affected.
  class TestShrinkEffect : public IShaderModule
  {
  public:
    std::string name() const override { return "test.shrink"; }
    ShaderKind kind() const override { return ShaderKind::Effect; }
    EffectPhase phase() const override { return EffectPhase::Color; }

    std::string snippet( ShaderStage stage, ShaderSlot slot ) const override
    {
      if( stage == ShaderStage::Geometry && slot == ShaderSlot::Call )
        // runs once per emitted vertex, just before EmitVertex()
        return R"(
{
  vec4 center = ( gl_in[0].gl_Position + gl_in[1].gl_Position
                  + gl_in[2].gl_Position ) / 3.0;
  gl_Position = mix( gl_Position, center, 0.3 );
}
)";
      return std::string();
    }

    void setupObjectUniforms( QOpenGLShaderProgram &,
                              GLComponent & ) const override {}
    void setupSceneUniforms( QOpenGLShaderProgram &,
                             GLWidgetManager & ) const override {}
  };
}

#endif