// "X-ray" transparency (Fresnel-like): the surface is transparent where it
// faces the viewer and opaque at its silhouette. The inside (nuclei,
// bundles) shows through while the outline of the head or cortex stays
// readable. Best with depth peeling on, so that transparent layers are
// sorted. Final opacity is also multiplied by the material opacity.

//@module name=anatomist.fresnel kind=effect phase=color
//@param center float 0.1 0.0 1.0 "Opacity facing the viewer"
//@param edge float 1.0 0.0 1.0 "Opacity at the silhouette"
//@param power float 2.0 0.5 8.0 "Edge sharpness"

//@fragment functions
float anatomistFresnel( vec3 n )
{
  // local viewer: correct in perspective views too
  vec3 v = normalize( -v_eyeVertexPosition.xyz );
  float facing = abs( dot( normalize( n ), v ) );   // 1 facing, 0 at the edge
  float e = pow( 1.0 - facing, u_anatomist_fresnel_power );
  return mix( u_anatomist_fresnel_center, u_anatomist_fresnel_edge, e );
}

//@fragment call
if( !u_normalIsDirection )   // lines have no surface to see through
  color.a *= anatomistFresnel( normal );
