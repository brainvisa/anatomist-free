// Fog: the color fades into the fog color with the distance to the camera
// (exponential fog).
//
// A window effect: AWindow3D::setFog() adds it to, or removes it from, the
// window effects. It runs in the Atmosphere phase, before depth peeling,
// which therefore sees the fogged color.
// The color is set by the window (RenderContext::setupOpenGLState()) to
// the background color; the density keeps its default unless changed.

//@module name=anatomist.fog kind=effect phase=atmosphere scope=window
//@param density float 0.01 0.0 0.2 "Density"
//@param color color 1 1 1 1 "Fog color"

//@fragment functions
vec4 anatomistFog( vec4 c )
{
  float dist = length( v_eyeVertexPosition.xyz );
  float f = clamp( exp( -u_anatomist_fog_density * dist ), 0.0, 1.0 );
  return mix( u_anatomist_fog_color, c, f );
}

//@fragment call
color = anatomistFog( color );
