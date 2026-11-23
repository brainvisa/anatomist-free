// Test module : mixes the color with a
// tint color, whose alpha is the strength. To remove once tested.

//@module name=test.filetint kind=effect phase=color
//@param tint color 0 1 0 0.5 "Tint color"
//@param enabled bool 1 "Enabled"

//@fragment functions
vec4 testFileTint( vec4 c )
{
  // u_test_filetint_tint and u_test_filetint_enabled are declared by
  // Anatomist, from the //@param lines
  if( !u_test_filetint_enabled )
    return c;
  return vec4( mix( c.rgb, u_test_filetint_tint.rgb, u_test_filetint_tint.a ),
               c.a );
}

//@fragment call
color = testFileTint( color );