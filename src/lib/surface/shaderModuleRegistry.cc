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
#include <anatomist/surface/dynamicShaderBuilder.h>
#include <anatomist/surface/glcomponent.h>
#include <anatomist/object/Object.h>
#include <anatomist/config/version.h>
#include <anatomist/misc/error.h>
#include <cartobase/config/paths.h>
#include <anatomist/surface/shaderProgramCache.h>
#include <anatomist/application/Anatomist.h>
#include <anatomist/window/Window.h>
#include <anatomist/window/glwidgetmanager.h>
#include <QCoreApplication>
#include <QDirIterator>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QOpenGLContext>
#include <QString>
#include <algorithm>
#include <iostream>
#include <list>
#include <tuple>

using namespace anatomist;
using namespace std;


namespace
{
  /* Module files loaded from directories, and the Qt watcher that reports
     their changes (see ShaderModuleRegistry::loadModuleFiles()). */
  struct FileWatch
  {
    QFileSystemWatcher *watcher = nullptr;
    map<string, string> fileModules;  // module file path -> module name
    set<string> dirs;                 // root module directories
    set<string> templates;            // shader template files in use
  };

  FileWatch & fileWatch()
  {
    static FileWatch fw;
    return fw;
  }

  map<int, ShaderModuleRegistry::ChangeListener> & listeners()
  {
    static map<int, ShaderModuleRegistry::ChangeListener> l;
    return l;
  }

  void notifyListeners()
  {
    // copy: a listener may add or remove listeners
    map<int, ShaderModuleRegistry::ChangeListener> l = listeners();
    for( auto & entry : l )
      entry.second();
  }

  /// adds a path to the watcher, if it is not already watched
  void watchPath( const string & path )
  {
    FileWatch & fw = fileWatch();
    if( !fw.watcher )
      return;
    QString qpath = QString::fromStdString( path );
    if( QFileInfo::exists( qpath ) && !fw.watcher->files().contains( qpath )
        && !fw.watcher->directories().contains( qpath ) )
      fw.watcher->addPath( qpath );
  }

  /// watches a root directory, its sub-directories and its module files
  void watchDirectory( const string & dir )
  {
    watchPath( dir );
    QDirIterator it( QString::fromStdString( dir ),
                     QDir::Dirs | QDir::NoDotAndDotDot,
                     QDirIterator::Subdirectories );
    while( it.hasNext() )
      watchPath( it.next().toStdString() );
  }

  /* Creates the watcher, once a Qt application exists (the registry may be
     used before), and watches everything loaded so far. */
  void ensureWatcher()
  {
    FileWatch & fw = fileWatch();
    if( fw.watcher || !QCoreApplication::instance() )
      return;

    /* QFileSystemWatcher emits directoryChanged() when a file is added to,
       removed from or renamed in a watched directory, and fileChanged()
       when a watched file is modified or removed. Its parent is the
       application, which deletes it on exit. */
    fw.watcher = new QFileSystemWatcher( QCoreApplication::instance() );
    QObject::connect( fw.watcher, &QFileSystemWatcher::directoryChanged,
                      []( const QString & )
                      { ShaderModuleRegistry::rescanModuleFiles(); } );
    QObject::connect( fw.watcher, &QFileSystemWatcher::fileChanged,
                      []( const QString & qpath )
                      {
                        string path = qpath.toStdString();
                        if( fileWatch().templates.count( path ) )
                          ShaderModuleRegistry::reloadTemplateFile( path );
                        else
                          ShaderModuleRegistry::reloadModuleFile( path );
                      } );

    for( const string & dir : fw.dirs )
      watchDirectory( dir );
    for( const auto & f : fw.fileModules )
      watchPath( f.first );
    for( const string & t : fw.templates )
      watchPath( t );
  }

  /* Compatibility of a module with a set of templates (checks 2 and 3 of
     ShaderModuleRegistry::isCompatible()).
     Key: module name, vertex, geometry, fragment template. */
  typedef tuple<string, string, string, string> CompatKey;
  struct CompatEntry
  {
    bool ok = true;
    string reason;
  };

  map<CompatKey, CompatEntry> & compatCache()
  {
    static map<CompatKey, CompatEntry> c;
    return c;
  }

  /* Compiles a module alone on templates. Returns 1 if it compiles, 0 if
     not, -1 if no OpenGL context is available to try. */
  int compileCheck( carto::rc_ptr<IShaderModule> module,
                    const string & vs, const string & fs, const string & gs,
                    string & reason )
  {
    /* At render time a context is current: use it (programs are shared
       between the contexts of all windows). From the user interface,
       none is: borrow the shared one, and release it after, so as not to
       leave a context current behind Qt's back. */
    // whatever type sharedWidget() returns (it has makeCurrent() and
    // doneCurrent(), as used in invalidatePrograms())
    decltype( GLWidgetManager::sharedWidget() ) shared = nullptr;
    if( !QOpenGLContext::currentContext() )
    {
      if( !QCoreApplication::instance() || !theAnatomist )
        return -1;
      shared = GLWidgetManager::sharedWidget();
      if( !shared )
        return -1;
      shared->makeCurrent();
      if( !QOpenGLContext::currentContext() )
        return -1;
    }

    dynamicShaderBuilder builder;
    string error;
    bool ok = builder.compiles(
      vector<carto::rc_ptr<IShaderModule> >( 1, module ), vs, fs, gs,
      &error );
    if( !ok )
      reason = "does not compile with " + vs + ", " + fs
        + ( gs.empty() ? string() : ", " + gs ) + ": " + error;

    if( shared )
      shared->doneCurrent();
    return ok ? 1 : 0;
  }

  /// true if the module registered under name was read from this file
  bool isModuleOfFile( const string & name, const string & path )
  {
    carto::rc_ptr<IShaderModule> m = ShaderModuleRegistry::module( name );
    GlslFileModule *fm = dynamic_cast<GlslFileModule *>( m.get() );
    return fm && fm->path() == path;
  }
}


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
    // anatomist.fog is a module file: shaders/modules/anatomist/fog.glsl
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
  FileWatch & fw = fileWatch();
  fw.dirs.insert( directory );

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
    {
      fw.fileModules[ path ] = module->name();
      ++count;
    }
  }

  ensureWatcher();
  watchDirectory( directory );
  for( const auto & f : fw.fileModules )
    watchPath( f.first );
  return count;
}


void ShaderModuleRegistry::rescanModuleFiles()
{
  FileWatch & fw = fileWatch();
  bool changed = false;

  // removed files: their modules go away
  for( auto it = fw.fileModules.begin(); it != fw.fileModules.end(); )
  {
    if( QFileInfo::exists( QString::fromStdString( it->first ) ) )
    {
      ++it;
      continue;
    }
    if( isModuleOfFile( it->second, it->first ) )
    {
      modules().erase( it->second );
      compatCache().clear();
      cout << "Shader module " << it->second << " removed (file "
           << it->first << " deleted)" << endl;
      changed = true;
    }
    it = fw.fileModules.erase( it );
  }

  // new files (and new sub-directories)
  for( const string & dir : fw.dirs )
  {
    watchDirectory( dir );
    QDirIterator it( QString::fromStdString( dir ),
                     QStringList() << "*.glsl", QDir::Files,
                     QDirIterator::Subdirectories );
    while( it.hasNext() )
    {
      string path = it.next().toStdString();
      if( fw.fileModules.count( path ) )
        continue;  // known: changes are handled by reloadModuleFile()
      string error;
      carto::rc_ptr<GlslFileModule> module
        = GlslFileModule::load( path, error );
      if( module.isNull() )
      {
        cerr << "Shader module file ignored: " << error << endl;
        continue;
      }
      if( registerModule( carto::rc_ptr<IShaderModule>( module.get() ) ) )
      {
        fw.fileModules[ path ] = module->name();
        watchPath( path );
        cout << "Shader module " << module->name() << " added from "
             << path << endl;
        changed = true;
      }
    }
  }

  if( changed )
  {
    invalidatePrograms();
    notifyListeners();
  }
}


void ShaderModuleRegistry::reloadModuleFile( const string & path )
{
  FileWatch & fw = fileWatch();

  /* Many editors save by writing a new file and renaming it over the old
     one: the watcher then stops watching the path. Watch it again. */
  watchPath( path );

  if( !QFileInfo::exists( QString::fromStdString( path ) ) )
    return;  // deleted: rescanModuleFiles() handles it

  string error;
  carto::rc_ptr<GlslFileModule> module = GlslFileModule::load( path, error );
  if( module.isNull() )
  {
    cerr << "Shader module file not reloaded, previous version kept: "
         << error << endl;
    return;
  }

  // the name may have changed in the file header
  auto known = fw.fileModules.find( path );
  if( known != fw.fileModules.end() && known->second != module->name()
      && isModuleOfFile( known->second, path ) )
    modules().erase( known->second );

  // replace only a module read from this same file, never another one
  bool sameFile = isModuleOfFile( module->name(), path );
  if( !registerModule( carto::rc_ptr<IShaderModule>( module.get() ),
                       sameFile ) )
    return;

  fw.fileModules[ path ] = module->name();
  cout << "Shader module " << module->name() << " reloaded from " << path
       << endl;
  invalidatePrograms();
  notifyListeners();
}


void ShaderModuleRegistry::watchTemplateFile( const string & path )
{
  FileWatch & fw = fileWatch();
  fw.templates.insert( path );
  ensureWatcher();
  watchPath( path );   // does nothing if already watched
}


void ShaderModuleRegistry::reloadTemplateFile( const string & path )
{
  // same as module files: an editor may have replaced the file
  watchPath( path );

  if( !QFileInfo::exists( QString::fromStdString( path ) ) )
    return;  // being replaced, or deleted: nothing to recompile with

  /* nothing to read here: the builder reads templates when it compiles.
     Recompiling is enough; a template with errors gives compile errors,
     and fixing it triggers this again. */
  cout << "Shader template " << path << " changed: recompiling" << endl;
  invalidatePrograms();
}


void ShaderModuleRegistry::invalidatePrograms()
{
  // templates or module code changed: compatibility must be checked again
  compatCache().clear();

  if( !QCoreApplication::instance() || !theAnatomist )
    return;

  // programs are deleted from the shared context
  GLWidgetManager::sharedWidget()->makeCurrent();
  ShaderProgramCache::instance().clear();

  /* windows keep their programs in their primitive lists until they are
     rebuilt: a refresh rebuilds them, compiling the programs again */
  set<AWindow *> windows = theAnatomist->getWindows();
  for( AWindow *w : windows )
    w->SetRefreshFlag();
  theAnatomist->Refresh();
}


int ShaderModuleRegistry::addChangeListener( ChangeListener listener )
{
  static int nextId = 0;
  ensureWatcher();  // the application exists once a window listens
  listeners()[ nextId ] = listener;
  return nextId++;
}


void ShaderModuleRegistry::removeChangeListener( int id )
{
  listeners().erase( id );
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
  compatCache().clear();  // a replaced module may fit other objects
  notifyListeners();
  return true;
}


bool ShaderModuleRegistry::unregisterModule( const string & name )
{
  if( modules().erase( name ) == 0 )
    return false;
  compatCache().clear();
  notifyListeners();
  return true;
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
  ensureWatcher();  // resolve() runs at render time: the application exists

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


bool ShaderModuleRegistry::isCompatible( const string & name, AObject & obj,
                                         string * reason )
{
  carto::rc_ptr<IShaderModule> m = module( name );
  if( m.isNull() )
  {
    if( reason )
      *reason = "unknown module";
    return false;
  }

  // 1. restrictions declared by the module
  vector<string> types = m->objectTypes();
  vector<string> excluded = m->excludedObjectTypes();
  if( !types.empty() || !excluded.empty() )
  {
    string type = AObject::objectTypeName( obj.type() );
    if( !types.empty()
        && find( types.begin(), types.end(), type ) == types.end() )
    {
      if( reason )
        *reason = "restricted to other object types (this one is \""
          + type + "\")";
      return false;
    }
    if( find( excluded.begin(), excluded.end(), type ) != excluded.end() )
    {
      if( reason )
        *reason = "excluded for objects of type \"" + type + "\"";
      return false;
    }
  }

  GLComponent *glc = obj.glAPI();
  if( !glc )
  {
    if( reason )
      *reason = "the object has no OpenGL rendering";
    return false;
  }
  string vs = glc->glVertexShaderTemplate();
  string fs = glc->glFragmentShaderTemplate();
  string gs = glc->glGeometryShaderTemplate();

  // 2. and 3., cached per (module, templates)
  CompatKey key( name, vs, gs, fs );
  auto & cache = compatCache();
  auto it = cache.find( key );
  if( it != cache.end() )
  {
    if( reason )
      *reason = it->second.reason;
    return it->second.ok;
  }

  CompatEntry entry;
  dynamicShaderBuilder builder;
  entry.ok = builder.canInject( *m, vs, fs, gs, &entry.reason );
  if( entry.ok )
  {
    int compiled = compileCheck( m, vs, fs, gs, entry.reason );
    if( compiled < 0 )
      return true;  // cannot tell yet: accept, and check again next time
    entry.ok = ( compiled == 1 );
  }

  cache[ key ] = entry;
  if( reason )
    *reason = entry.reason;
  return entry.ok;
}


vector<string> ShaderModuleRegistry::compatibleModuleNames(
  ShaderKind kind, const vector<AObject *> & objects )
{
  vector<string> names;
  for( const string & n : moduleNames( kind ) )
    for( AObject *o : objects )
      if( o && isCompatible( n, *o ) )
      {
        names.push_back( n );
        break;
      }
  return names;
}
