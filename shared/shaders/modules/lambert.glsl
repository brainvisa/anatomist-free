// Lambert illumination model: diffuse light only, no specular highlight.
// Matte rendering, as in publication figures: colour maps are never washed
// out by a highlight. Same light and material inputs as Blinn-Phong
// (gl_LightSource[0], u_materialAmbient), two-sided, and lines whose
// "normal" holds their direction (u_normalIsDirection) are lit as thin tubes.

//@module name=anatomist.lambert kind=illumination

//@fragment functions
vec3 anatomistLambert( vec3 base, vec3 n )
{
  vec3 l = normalize( v_directionLight );
  float d;
  if( u_normalIsDirection )
  {
    // line: n is the tangent T; diffuse term of a tube around it
    vec3 t = normalize( n );
    float lt = dot( l, t );
    d = sqrt( max( 1.0 - lt * lt, 0.0 ) );
  }
  else
    d = abs( dot( normalize( n ), l ) );   // two-sided, like Blinn-Phong

  vec3 ambient = ( gl_LightSource[0].ambient.rgb + gl_LightModel.ambient.rgb )
                 * u_materialAmbient.rgb;
  return ambient + base * gl_LightSource[0].diffuse.rgb * d;
}

//@fragment call
color.rgb = anatomistLambert( color.rgb, normal );
