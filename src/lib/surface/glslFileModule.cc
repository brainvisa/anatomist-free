#include <anatomist/surface/glslFileModule.h>
#include <QFile>
#include <QString>
#include <QTextStream>
#include <sstream>
#include <vector>
#include <cctype>
#include <cstdlib>

using namespace anatomist;
using namespace std;


namespace
{
  string trim( const string & s )
  {
    size_t b = s.find_first_not_of( " \t\r" );
    if( b == string::npos )
      return string();
    size_t e = s.find_last_not_of( " \t\r" );
    return s.substr( b, e - b + 1 );
  }

  vector<string> words( const string & s )
  {
    vector<string> out;
    istringstream in( s );
    string w;
    while( in >> w )
      out.push_back( w );
    return out;
  }

  /** Words of a //@module header: like words(), but a double-quoted part
      may contain blanks (objects="SURFACE,TEXTURED SURF."). Quotes are
      removed. Returns false on an unterminated quote. */
  bool headerWords( const string & s, vector<string> & out )
  {
    string w;
    bool inQuote = false, inWord = false;
    for( char c : s )
    {
      if( c == '"' )
      {
        inQuote = !inQuote;
        inWord = true;
      }
      else if( !inQuote && isspace( static_cast<unsigned char>( c ) ) )
      {
        if( inWord )
          out.push_back( w );
        w.clear();
        inWord = false;
      }
      else
      {
        w += c;
        inWord = true;
      }
    }
    if( inWord )
      out.push_back( w );
    return !inQuote;
  }

  /// Splits a comma-separated list, trimming each item; drops empty items.
  vector<string> commaList( const string & s )
  {
    vector<string> out;
    size_t b = 0;
    while( b <= s.size() )
    {
      size_t e = s.find( ',', b );
      if( e == string::npos )
        e = s.size();
      string item = trim( s.substr( b, e - b ) );
      if( !item.empty() )
        out.push_back( item );
      b = e + 1;
    }
    return out;
  }

  bool parseStage( const string & s, ShaderStage & stage )
  {
    if( s == "vertex" )   { stage = ShaderStage::Vertex;   return true; }
    if( s == "geometry" ) { stage = ShaderStage::Geometry; return true; }
    if( s == "fragment" ) { stage = ShaderStage::Fragment; return true; }
    return false;
  }

  bool parseSlot( const string & s, ShaderSlot & slot )
  {
    if( s == "uniforms" )  { slot = ShaderSlot::Uniforms;  return true; }
    if( s == "functions" ) { slot = ShaderSlot::Functions; return true; }
    if( s == "begin" )     { slot = ShaderSlot::Begin;     return true; }
    if( s == "call" )      { slot = ShaderSlot::Call;      return true; }
    return false;
  }

  bool parseParamType( const string & s, ShaderParameter::Type & t )
  {
    if( s == "float" ) { t = ShaderParameter::Float; return true; }
    if( s == "int" )   { t = ShaderParameter::Int;   return true; }
    if( s == "bool" )  { t = ShaderParameter::Bool;  return true; }
    if( s == "vec2" )  { t = ShaderParameter::Vec2;  return true; }
    if( s == "vec3" )  { t = ShaderParameter::Vec3;  return true; }
    if( s == "vec4" )  { t = ShaderParameter::Vec4;  return true; }
    if( s == "color" ) { t = ShaderParameter::Color; return true; }
    return false;
  }

  bool parseNumber( const string & s, float & value )
  {
    if( s == "true" )  { value = 1.f; return true; }
    if( s == "false" ) { value = 0.f; return true; }
    char *end = nullptr;
    value = strtof( s.c_str(), &end );
    return end && *end == '\0' && end != s.c_str();
  }

  bool validIdentifier( const string & s )
  {
    if( s.empty() )
      return false;
    for( char c : s )
      if( !isalnum( static_cast<unsigned char>( c ) ) && c != '_' )
        return false;
    return true;
  }

  /** Parses the arguments of a //@param directive (after "param").
      Returns an empty string, or the reason of a failure. */
  string parseParam( const string & args, ShaderParameter & p )
  {
    // the label is the quoted part, at the end
    string rest = args, label;
    size_t q = rest.find( '"' );
    if( q != string::npos )
    {
      size_t q2 = rest.rfind( '"' );
      if( q2 == q )
        return "unterminated label quote";
      label = rest.substr( q + 1, q2 - q - 1 );
      rest = rest.substr( 0, q );
    }

    vector<string> w = words( rest );
    if( w.size() < 2 )
      return "expected //@param <name> <type> <default...> [<min> <max>] [\"label\"]";
    p.name = w[0];
    if( !validIdentifier( p.name ) )
      return "parameter name '" + p.name + "' must be letters, digits or _";
    if( !parseParamType( w[1], p.type ) )
      return "unknown parameter type '" + w[1]
        + "' (float, int, bool, vec2, vec3, vec4, color)";

    unsigned n = ShaderParameter::components( p.type );
    size_t nvalues = w.size() - 2;
    if( nvalues != n && nvalues != n + 2 )
      return "parameter " + p.name + ": expected " + to_string( n )
        + " default value(s), optionally followed by min and max";

    vector<float> values( nvalues );
    for( size_t i = 0; i < nvalues; ++i )
      if( !parseNumber( w[i + 2], values[i] ) )
        return "parameter " + p.name + ": '" + w[i + 2] + "' is not a number";

    p.defaultValue.assign( values.begin(), values.begin() + n );
    if( nvalues == n + 2 )
    {
      p.minimum = values[n];
      p.maximum = values[n + 1];
    }
    else if( p.type == ShaderParameter::Int )
    {
      p.minimum = 0.f;
      p.maximum = 100.f;
    }
    p.label = label.empty() ? p.name : label;
    return string();
  }

  bool parsePhase( const string & s, EffectPhase & phase )
  {
    if( s == "discard" )    { phase = EffectPhase::Discard;    return true; }
    if( s == "color" )      { phase = EffectPhase::Color;      return true; }
    if( s == "atmosphere" ) { phase = EffectPhase::Atmosphere; return true; }
    return false;  // "output" is reserved to Anatomist
  }
}


carto::rc_ptr<GlslFileModule> GlslFileModule::parse( const string & source,
                                                     const string & origin,
                                                     string & error )
{
  carto::rc_ptr<GlslFileModule> module( new GlslFileModule );
  bool hasHeader = false, hasKind = false, inSection = false;
  pair<ShaderStage, ShaderSlot> section;

  istringstream in( source );
  string line;
  int lineNumber = 0;

  auto fail = [ & ]( const string & message )
  {
    error = origin + ":" + to_string( lineNumber ) + ": " + message;
    return carto::rc_ptr<GlslFileModule>();
  };

  while( getline( in, line ) )
  {
    ++lineNumber;
    string t = trim( line );

    if( t.compare( 0, 3, "//@" ) != 0 )
    {
      // GLSL code: kept in the current section
      if( inSection )
        module->_snippets[ section ] += line + "\n";
      else if( !t.empty() && t.compare( 0, 2, "//" ) != 0 )
        return fail( "GLSL code outside of any //@<stage> <slot> section" );
      continue;
    }

    vector<string> w = words( t.substr( 3 ) );
    if( w.empty() )
      return fail( "empty directive" );

    if( w[0] == "module" )
    {
      if( hasHeader )
        return fail( "second //@module header" );
      hasHeader = true;
      // again, keeping quoted values (object type names may hold blanks)
      w.clear();
      if( !headerWords( t.substr( 3 ), w ) )
        return fail( "unterminated quote in the //@module header" );
      for( size_t i = 1; i < w.size(); ++i )
      {
        size_t eq = w[i].find( '=' );
        if( eq == string::npos )
          return fail( "expected key=value, got '" + w[i] + "'" );
        string key = w[i].substr( 0, eq ), value = w[i].substr( eq + 1 );
        if( key == "name" )
          module->_name = value;
        else if( key == "kind" )
        {
          if( value == "illumination" )
            module->_kind = ShaderKind::Illumination;
          else if( value == "effect" )
            module->_kind = ShaderKind::Effect;
          else
            return fail( "kind must be illumination or effect, not '"
                         + value + "'" );
          hasKind = true;
        }
        else if( key == "phase" )
        {
          if( !parsePhase( value, module->_phase ) )
            return fail( "phase must be discard, color or atmosphere, not '"
                         + value + "'" );
        }
        else if( key == "scope" )
        {
          if( value == "window" )
            module->_windowOnly = true;
          else if( value == "object" )
            module->_windowOnly = false;
          else
            return fail( "scope must be object or window, not '"
                         + value + "'" );
        }
        else if( key == "objects" )
        {
          module->_objectTypes = commaList( value );
          if( module->_objectTypes.empty() )
            return fail( "objects= needs at least one object type name" );
        }
        else if( key == "exclude" )
        {
          module->_excludedObjectTypes = commaList( value );
          if( module->_excludedObjectTypes.empty() )
            return fail( "exclude= needs at least one object type name" );
        }
        else
          return fail( "unknown key '" + key + "'" );
      }
      if( module->_name.empty() )
        return fail( "the //@module header needs name=<owner>.<module>" );
      if( !hasKind )
        return fail( "the //@module header needs kind=illumination|effect" );
      continue;
    }

    if( !hasHeader )
      return fail( "the file must start with a //@module header" );

    if( w[0] == "param" )
    {
      ShaderParameter p;
      size_t pos = t.find( "param" ) + 5;
      string reason = parseParam( t.substr( pos ), p );
      if( !reason.empty() )
        return fail( reason );
      for( const ShaderParameter & other : module->_parameters )
        if( other.name == p.name )
          return fail( "parameter " + p.name + " declared twice" );
      module->_parameters.push_back( p );
      continue;
    }

    // section directive: //@<stage> <slot>
    ShaderStage stage;
    ShaderSlot slot;
    if( w.size() != 2 || !parseStage( w[0], stage ) || !parseSlot( w[1], slot ) )
      return fail( "expected //@<vertex|geometry|fragment> "
                   "<uniforms|functions|begin|call>" );
    section = make_pair( stage, slot );
    inSection = true;
  }

  if( !hasHeader )
  {
    lineNumber = 1;
    return fail( "no //@module header" );
  }
  return module;
}


carto::rc_ptr<GlslFileModule> GlslFileModule::load( const string & path,
                                                    string & error )
{
  QFile file( QString::fromStdString( path ) );
  if( !file.open( QIODevice::ReadOnly | QIODevice::Text ) )
  {
    error = path + ": cannot open file";
    return carto::rc_ptr<GlslFileModule>();
  }
  QTextStream in( &file );
  carto::rc_ptr<GlslFileModule> module
    = parse( in.readAll().toStdString(), path, error );
  if( !module.isNull() )
    module->_path = path;
  return module;
}


string GlslFileModule::snippet( ShaderStage stage, ShaderSlot slot ) const
{
  auto it = _snippets.find( make_pair( stage, slot ) );
  if( it == _snippets.end() )
    return string();
  return it->second;
}
