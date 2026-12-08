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


#include <QFile>
#include <QFileInfo>
#include <QtGlobal>
#include <QTextStream>
#include <QString>
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>
#include <iostream>
#include <list>
#include <vector>
#include <anatomist/config/version.h>

#include <anatomist/surface/dynamicShaderBuilder.h>
#include <anatomist/surface/shaderModuleRegistry.h>
#include <cartobase/config/paths.h>

using namespace anatomist;
using namespace std;


namespace
{
  /// Replaces every occurrence of \p from in \p s by \p to.
  void replaceAll( string & s, const string & from, const string & to )
  {
    if( from.empty() )
      return;
    size_t pos = 0;
    while( ( pos = s.find( from, pos ) ) != string::npos )
    {
      s.replace( pos, from.size(), to );
      pos += to.size();
    }
  }

  /// Position of the first character that is neither blank nor in a comment.
  size_t firstCodePosition( const string & s )
  {
    size_t i = 0, n = s.size();
    while( i < n )
    {
      if( isspace( static_cast<unsigned char>( s[i] ) ) )
        ++i;
      else if( s.compare( i, 2, "//" ) == 0 )
      {
        size_t e = s.find( '\n', i );
        i = ( e == string::npos ) ? n : e + 1;
      }
      else if( s.compare( i, 2, "/*" ) == 0 )
      {
        size_t e = s.find( "*/", i + 2 );
        i = ( e == string::npos ) ? n : e + 2;
      }
      else
        break;
    }
    return i;
  }

  /** GLSL version declared by a shader source (its #version directive,
      which may only be preceded by blanks and comments), or 0 if none. */
  int declaredGLSLVersion( const string & source )
  {
    size_t i = firstCodePosition( source );
    if( source.compare( i, 8, "#version" ) != 0 )
      return 0;
    return atoi( source.c_str() + i + 8 );  // atoi skips the blanks
  }

  const char * slotName( ShaderSlot slot )
  {
    switch( slot )
    {
      case ShaderSlot::Uniforms:  return "Uniforms";
      case ShaderSlot::Functions: return "Functions";
      case ShaderSlot::Begin:     return "Begin";
      case ShaderSlot::Call:      return "Call";
    }
    return "";
  }

  const char * stageName( ShaderStage stage )
  {
    switch( stage )
    {
      case ShaderStage::Vertex:   return "Vertex";
      case ShaderStage::Geometry: return "Geometry";
      case ShaderStage::Fragment: return "Fragment";
    }
    return "";
  }

  const ShaderSlot allSlots[] = { ShaderSlot::Uniforms, ShaderSlot::Functions,
                                  ShaderSlot::Begin, ShaderSlot::Call };
}


dynamicShaderBuilder::dynamicShaderBuilder()
  : m_GLSLversion( 420 ),
    m_anatomistVersion( to_string( ANATOMIST_VERSION_MAJOR ) + "."
                        + to_string( ANATOMIST_VERSION_MINOR ) )
{
}


void dynamicShaderBuilder::setGLSLVersion( int version )
{
  m_GLSLversion = version;
}


void dynamicShaderBuilder::setIlluminationModel( carto::rc_ptr<IShaderModule> model )
{
  m_illuminationModel = model;
}


void dynamicShaderBuilder::addEffect( carto::rc_ptr<IShaderModule> effect )
{
  m_effects.push_back( effect );
}


bool dynamicShaderBuilder::setModules(
  const vector<carto::rc_ptr<IShaderModule> > & shaderModules )
{
  resetBuildState();

  for( const auto & module : shaderModules )
  {
    if( module.isNull() )
      continue;
    if( module->isIlluminationModel() )
    {
      if( !m_illuminationModel.isNull() )
      {
        string msg = "several illumination models: "
          + m_illuminationModel->name() + " and " + module->name();
        m_lastError = msg;
        if( !m_quiet )
          cerr << "Shader build error: " << msg << endl;
        return false;
      }
      m_illuminationModel = module;
    }
    else
      m_effects.push_back( module );
  }

  // effects: phase order, then name order, so that the generated code
  // never depends on the order in which plugins registered their modules
  stable_sort( m_effects.begin(), m_effects.end(),
               []( const carto::rc_ptr<IShaderModule> & a,
                   const carto::rc_ptr<IShaderModule> & b )
               {
                 if( a->phase() != b->phase() )
                   return static_cast<int>( a->phase() )
                     < static_cast<int>( b->phase() );
                 return a->name() < b->name();
               } );
  return true;
}


string dynamicShaderBuilder::readShaderFile( const string & fileName ) const
{
  string filePath;

  if( QFileInfo( QString::fromStdString( fileName ) ).isAbsolute() )
    filePath = fileName;
  else
  {
    // every templates directory (Anatomist, then plugins), in search order
    list<string> dirs = carto::Paths::findResourceFiles(
      "shaders/templates", "anatomist", m_anatomistVersion );
    for( const string & dir : dirs )
    {
      string candidate = dir + "/" + fileName;
      if( QFile::exists( QString::fromStdString( candidate ) ) )
      {
        filePath = candidate;
        break;
      }
    }
    if( filePath.empty() )
    {
      cerr << "Shader build error: template " << fileName
           << " not found in shaders/templates" << endl;
      return string();
    }
  }

  QFile file( QString::fromStdString( filePath ) );
  if( !file.open( QIODevice::ReadOnly | QIODevice::Text ) )
  {
    cerr << "Shader build error: could not open shader file " << filePath
         << endl;
    return string();
  }

  QTextStream in( &file );
  string content = in.readAll().toStdString();

  // recompile when this template is edited while Anatomist runs
  ShaderModuleRegistry::watchTemplateFile( filePath );

  // a file that declares its own version keeps it (e.g. a plugin program
  // written for another GLSL version): adding ours would make two
  // #version directives, which does not compile
  int version = declaredGLSLVersion( content );
  if( version != 0 )
  {
    // the depth peeling snippets need explicit output locations,
    // unsigned samplers and gl_PrimitiveID in the fragment shader
    if( version < 330 && content.find( "{Effect" ) != string::npos )
      cerr << "Shader warning: " << filePath << " declares #version "
           << version << ", but module snippets (depth peeling) need 330 "
           << "or more" << endl;
    return content;
  }

  return "#version " + to_string( m_GLSLversion ) + " compatibility\n"
    + content;
}


namespace
{
  /** Code of a module for a stage and a slot. In the Uniforms slot, the
      uniforms of the module parameters are declared first, in every stage
      where the module has code (a module without any code in a stage, e.g.
      a module that only sets the uniforms of a plugin's own templates,
      gets no declaration there). */
  string moduleCode( const IShaderModule & module, ShaderStage stage,
                     ShaderSlot slot )
  {
    string code = module.snippet( stage, slot );
    if( slot != ShaderSlot::Uniforms )
      return code;

    vector<ShaderParameter> params = module.parameters();
    if( params.empty() )
      return code;

    bool usedInStage = !code.empty();
    for( ShaderSlot s : allSlots )
      if( !usedInStage && s != ShaderSlot::Uniforms )
        usedInStage = !module.snippet( stage, s ).empty();
    if( !usedInStage )
      return code;

    string decl;
    for( const ShaderParameter & p : params )
      decl += string( "uniform " ) + ShaderParameter::glslType( p.type ) + " "
        + ShaderParameter::uniformName( module.name(), p.name ) + ";\n";
    return decl + code;
  }
}


string dynamicShaderBuilder::generateShaderSource( const string & templateSource,
                                                   ShaderStage stage ) const
{
  string shaderSource = templateSource;

  for( ShaderSlot slot : allSlots )
  {
    // illumination model
    string illumination;
    if( !m_illuminationModel.isNull() )
      illumination = moduleCode( *m_illuminationModel, stage, slot );
    replaceAll( shaderSource,
                string( "{Illumination Model " ) + slotName( slot ) + "}",
                illumination + "\n" );

    // effects, already sorted
    string effects;
    for( const auto & effect : m_effects )
    {
      string code = moduleCode( *effect, stage, slot );
      if( !code.empty() )
        effects += "// --- " + effect->name() + "\n" + code + "\n";
    }
    replaceAll( shaderSource,
                string( "{Effect " ) + slotName( slot ) + "}",
                effects + "\n" );
  }

  return shaderSource;
}


string dynamicShaderBuilder::moduleList() const
{
  string list;
  if( !m_illuminationModel.isNull() )
    list = m_illuminationModel->name();
  for( const auto & effect : m_effects )
    list += ( list.empty() ? "" : ", " ) + effect->name();
  return list.empty() ? string( "(none)" ) : list;
}


bool dynamicShaderBuilder::addStage( QOpenGLShaderProgram & program,
                                     QOpenGLShader::ShaderType type,
                                     const string & templateName,
                                     ShaderStage stage )
{
  string templateSource = readShaderFile( templateName );
  if( templateSource.empty() )
  {
    m_lastError = "template " + templateName + " not readable";
    return false;
  }

  string source = generateShaderSource( templateSource, stage );
  if( !program.addShaderFromSourceCode( type, QString::fromStdString( source ) ) )
  {
    m_lastError = string( stageName( stage ) ) + " shader: "
      + program.log().toStdString();
    if( !m_quiet )
      cerr << stageName( stage ) << " shader error in " << templateName
           << ", modules: " << moduleList() << "\n"
           << program.log().toStdString() << endl;
    return false;
  }
  return true;
}


carto::rc_ptr<QOpenGLShaderProgram> dynamicShaderBuilder::initShader(
  const vector<carto::rc_ptr<IShaderModule> > & shaderModules,
  const string & vsTemplate, const string & fsTemplate,
  const string & gsTemplate )
{
  // modules first: every stage, including the vertex shader, gets them
  if( !setModules( shaderModules ) )
    return carto::rc_ptr<QOpenGLShaderProgram>();

  carto::rc_ptr<QOpenGLShaderProgram> program( new QOpenGLShaderProgram() );
  program->create();

  if( !addStage( *program, QOpenGLShader::Vertex, vsTemplate,
                 ShaderStage::Vertex ) )
    return carto::rc_ptr<QOpenGLShaderProgram>();

  if( !gsTemplate.empty()
      && !addStage( *program, QOpenGLShader::Geometry, gsTemplate,
                    ShaderStage::Geometry ) )
    return carto::rc_ptr<QOpenGLShaderProgram>();

  if( !addStage( *program, QOpenGLShader::Fragment, fsTemplate,
                 ShaderStage::Fragment ) )
    return carto::rc_ptr<QOpenGLShaderProgram>();

  // fixed locations for the attributes plugins set inside display lists
  // (see shaderattributes); harmless if the program does not declare them
  program->bindAttributeLocation( shaderattributes::UnlitName,
                                  shaderattributes::Unlit );

  if( !program->link() )
  {
    m_lastError = "link: " + program->log().toStdString();
    if( m_quiet )
      return carto::rc_ptr<QOpenGLShaderProgram>();
    cerr << "Shader link error (" << vsTemplate << ", " << fsTemplate
         << ( gsTemplate.empty() ? "" : ", " + gsTemplate )
         << "), modules: " << moduleList() << "\n"
         << program->log().toStdString() << endl;
    return carto::rc_ptr<QOpenGLShaderProgram>();
  }

  return program;
}


carto::rc_ptr<QOpenGLShaderProgram> dynamicShaderBuilder::initBlendingShader()
{
  carto::rc_ptr<QOpenGLShaderProgram> program( new QOpenGLShaderProgram() );
  program->create();

  string vertexSource = readShaderFile( "blend.vs.glsl" );
  string fragmentSource = readShaderFile( "blend.fs.glsl" );
  if( vertexSource.empty() || fragmentSource.empty() )
    return carto::rc_ptr<QOpenGLShaderProgram>();

  if( !program->addShaderFromSourceCode( QOpenGLShader::Vertex,
                                         QString::fromStdString( vertexSource ) ) )
  {
    cerr << "Blend vertex shader error: " << program->log().toStdString() << endl;
    return carto::rc_ptr<QOpenGLShaderProgram>();
  }

  if( !program->addShaderFromSourceCode( QOpenGLShader::Fragment,
                                         QString::fromStdString( fragmentSource ) ) )
  {
    cerr << "Blend fragment shader error: " << program->log().toStdString() << endl;
    return carto::rc_ptr<QOpenGLShaderProgram>();
  }

  if( !program->link() )
  {
    cerr << "Blend shader link error: " << program->log().toStdString() << endl;
    return carto::rc_ptr<QOpenGLShaderProgram>();
  }

  return program;
}


void dynamicShaderBuilder::resetBuildState()
{
  m_effects.clear();
  m_illuminationModel.reset();
}


namespace
{
  /// Qt message handler that drops everything: QOpenGLShader prints the
  /// compiler log with qWarning(), which compiles() must not show
  void silentMessageHandler( QtMsgType, const QMessageLogContext &,
                             const QString & )
  {
  }

  /// First lines of a compiler log, for a one-line warning
  string firstLines( const string & log, int n = 3 )
  {
    size_t pos = 0;
    for( int i = 0; i < n && pos != string::npos; ++i )
    {
      pos = log.find( '\n', pos );
      if( pos != string::npos )
        ++pos;
    }
    return pos == string::npos ? log : log.substr( 0, pos );
  }
}


bool dynamicShaderBuilder::canInject( const IShaderModule & module,
                                      const string & vsTemplate,
                                      const string & fsTemplate,
                                      const string & gsTemplate,
                                      string * reason ) const
{
  struct StageTemplate { ShaderStage stage; const string & name; };
  const StageTemplate stages[] = { { ShaderStage::Vertex, vsTemplate },
                                   { ShaderStage::Geometry, gsTemplate },
                                   { ShaderStage::Fragment, fsTemplate } };
  string prefix = module.isIlluminationModel() ? "{Illumination Model "
                                               : "{Effect ";
  bool hasCode = false, stageFound = false;

  for( const StageTemplate & st : stages )
  {
    vector<ShaderSlot> used;
    for( ShaderSlot slot : allSlots )
      if( !module.snippet( st.stage, slot ).empty() )
        used.push_back( slot );
    if( used.empty() )
      continue;
    hasCode = true;
    if( st.name.empty() )
      continue;  // the object has no such stage (geometry)

    string source = readShaderFile( st.name );
    if( source.empty() )
    {
      if( reason )
        *reason = "template " + st.name + " not found";
      return false;
    }
    for( ShaderSlot slot : used )
    {
      string placeholder = prefix + slotName( slot ) + "}";
      if( source.find( placeholder ) == string::npos )
      {
        if( reason )
          *reason = st.name + " has no " + placeholder + " placeholder";
        return false;
      }
    }
    stageFound = true;
  }

  if( hasCode && !stageFound )
  {
    if( reason )
      *reason = "the object has none of the shader stages the module "
                "writes to";
    return false;
  }
  return true;
}


bool dynamicShaderBuilder::compiles(
  const vector<carto::rc_ptr<IShaderModule> > & shaderModules,
  const string & vsTemplate, const string & fsTemplate,
  const string & gsTemplate, string * error )
{
  bool wasQuiet = m_quiet;
  m_quiet = true;
  m_lastError.clear();
  QtMessageHandler previous = qInstallMessageHandler( silentMessageHandler );

  carto::rc_ptr<QOpenGLShaderProgram> program
    = initShader( shaderModules, vsTemplate, fsTemplate, gsTemplate );

  qInstallMessageHandler( previous );
  m_quiet = wasQuiet;

  bool ok = !program.isNull();
  if( !ok && error )
    *error = firstLines( m_lastError );
  return ok;  // program released here, in the current context
}
