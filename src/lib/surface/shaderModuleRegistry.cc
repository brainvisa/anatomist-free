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


#include <anatomist/surface/shaderModuleRegistry.h>
#include <anatomist/surface/blinnPhongIlluminationModel.h>
#include <anatomist/surface/depthPeelingEffect.h>
#include <anatomist/surface/glslFileModule.h>
#include <anatomist/config/version.h>
#include <anatomist/misc/error.h>
#include <cartobase/config/paths.h>
#include <QDirIterator>
#include <QString>
#include <iostream>
#include <list>

#include "testShaderModules.h" //test to remove

using namespace anatomist;
using namespace std;


map<string, carto::rc_ptr<IShaderModule> > & ShaderModuleRegistry::modules()
{
  // built once, on first use (thread-safe static init since C++11),
  // with the modules provided by Anatomist itself
  static map<string, carto::rc_ptr<IShaderModule> > m = []
  {
    map<string, carto::rc_ptr<IShaderModule> > r;
    auto add = [ &r ]( IShaderModule * mod )
    {
      r[ mod->name() ] = carto::rc_ptr<IShaderModule>( mod );
    };
    add( new BlinnPhongIlluminationModel );
    add( new DepthPeelingEffect );
    add( new TestShrinkEffect ); //test to remove
    return r;
  }();

  // .glsl module files of the shaders/modules resource directories, loaded
  // once, right after the table exists (loadModuleFiles() calls modules()
  // again: the flag is set first, so that this block runs only once)
  static bool filesLoaded = false;
  if( !filesLoaded )
  {
    filesLoaded = true;
    string version = to_string( ANATOMIST_VERSION_MAJOR ) + "."
      + to_string( ANATOMIST_VERSION_MINOR );
    list<string> dirs = carto::Paths::findResourceFiles(
      "shaders/modules", "anatomist", version );
    for( const string & dir : dirs )
      loadModuleFiles( dir );
  }

  return m;
}


int ShaderModuleRegistry::loadModuleFiles( const string & directory,
                                           bool replace )
{
  int count = 0;
  // QDirIterator walks the directory and its sub-directories, returning
  // the paths of the files that match the name filter
  QDirIterator it( QString::fromStdString( directory ),
                   QStringList() << "*.glsl", QDir::Files,
                   QDirIterator::Subdirectories );
  while( it.hasNext() )
  {
    string path = it.next().toStdString();
    string error;
    carto::rc_ptr<GlslFileModule> module = GlslFileModule::load( path, error );
    if( module.isNull() )
    {
      cerr << "Shader module file ignored: " << error << endl;
      continue;
    }
    // rc_ptr is intrusive (RCObject): building a second rc_ptr from the
    // same object shares its counter
    if( registerModule( carto::rc_ptr<IShaderModule>( module.get() ), replace ) )
      ++count;
  }
  return count;
}


bool ShaderModuleRegistry::registerModule( carto::rc_ptr<IShaderModule> module,
                                           bool replace )
{
  if( module.isNull() )
  {
    AWarning( "ShaderModuleRegistry::registerModule: null module" );
    return false;
  }

  string name = module->name();
  if( name.empty() )
  {
    AWarning( "ShaderModuleRegistry::registerModule: module without name" );
    return false;
  }

  if( module->kind() == ShaderKind::Effect
      && module->phase() == EffectPhase::Output
      && name.compare( 0, 10, "anatomist." ) != 0 )
  {
    cerr << "ShaderModuleRegistry: module " << name
         << " uses the Output phase, reserved to Anatomist: refused" << endl;
    return false;
  }

  auto & m = modules();
  auto it = m.find( name );
  if( it != m.end() && !replace )
  {
    cerr << "ShaderModuleRegistry: a module named " << name
         << " is already registered: refused" << endl;
    return false;
  }

  m[ name ] = module;
  return true;
}


bool ShaderModuleRegistry::unregisterModule( const string & name )
{
  return modules().erase( name ) != 0;
}


carto::rc_ptr<IShaderModule> ShaderModuleRegistry::module( const string & name )
{
  auto & m = modules();
  auto it = m.find( name );
  if( it == m.end() )
    return carto::rc_ptr<IShaderModule>();
  return it->second;
}


vector<string> ShaderModuleRegistry::moduleNames()
{
  vector<string> names;
  for( const auto & entry : modules() )
    names.push_back( entry.first );
  return names;
}


vector<string> ShaderModuleRegistry::moduleNames( ShaderKind kind )
{
  vector<string> names;
  for( const auto & entry : modules() )
    if( entry.second->kind() == kind )
      names.push_back( entry.first );
  return names;
}


vector<carto::rc_ptr<IShaderModule> >
ShaderModuleRegistry::resolve( const set<string> & names )
{
  vector<carto::rc_ptr<IShaderModule> > out;
  auto & m = modules();
  for( const string & name : names )
  {
    auto it = m.find( name );
    if( it != m.end() )
      out.push_back( it->second );
    else
    {
      // resolve() runs at every render: warn once per name
      static set<string> warned;
      if( warned.insert( name ).second )
        cerr << "ShaderModuleRegistry::resolve: unknown shader module "
             << name << " (ignored)" << endl;
    }
  }
  return out;
}


void ShaderModuleRegistry::printModules()
{
  for( const auto & entry : modules() )
    entry.second->printModule();
}