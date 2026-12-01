// Back faces in a uniform colour. With clip planes, the inside of a cut
// surface becomes visible: painting it in one flat colour shows at once
// where the surface is cut. Needs face culling off on the object (material
// property RenderFaceCulling), otherwise back faces are not drawn at all.
// Points and lines are always front facing: they are not affected.

//@module name=anatomist.backFace kind=effect phase=color
//@param color color 0.95 0.8 0.3 1 "Back face color"
//@param shading float 0.3 0.0 1.0 "Keep lighting"

//@fragment functions
vec4 anatomistBackFace( vec4 c )
{
  if( gl_FrontFacing )
    return c;
  // shading = 0: flat colour; 1: colour modulated by the lit brightness
  float lum = dot( c.rgb, vec3( 0.299, 0.587, 0.114 ) );
  vec3 face = u_anatomist_backFace_color.rgb;
  vec3 shaded = face * clamp( lum * 1.5, 0.0, 1.0 );
  return vec4( mix( face, shaded, u_anatomist_backFace_shading ), c.a );
}

//@fragment call
color = anatomistBackFace( color );
