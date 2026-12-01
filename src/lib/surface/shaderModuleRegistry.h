#ifndef ANATOMIST_SURFACE_SHADERMODULEREGISTRY_H
#define ANATOMIST_SURFACE_SHADERMODULEREGISTRY_H

#include <anatomist/surface/shaderTypes.h>
#include <anatomist/surface/IShaderModule.h>
#include <cartobase/smart/rcptr.h>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace anatomist
{
  /**
  * \class ShaderModuleRegistry
  * \brief Application-wide registry of shader modules, by name.
  *
  * \details
  * Holds one instance of each shader module (IShaderModule), shared by all
  * shader programs and all windows.
  *
  * Anatomist modules (shadermodules::BlinnPhong,
  * shadermodules::DepthPeeling) are registered on first use. Plugins
  * register theirs in Module::shaderModulesDeclaration():
  * \code
  * void MyPluginModule::shaderModulesDeclaration()
  * {
  *   ShaderModuleRegistry::registerModule(
  *     carto::rc_ptr<IShaderModule>( new ContourEffect ) );
  * }
  * \endcode
  *
  * Module combinations are not registered: resolve() builds the list of
  * modules of a program on demand, from a set of names.
  *
  * \warning Not thread-safe: use from the GUI thread only.
  */
  class ShaderModuleRegistry
  {
  public:
    /**
    * \brief Registers a module under its name().
    *
    * A name already registered is refused with a warning, unless
    * \p replace is true (used to reload a module).
    *
    * \return True if the module was registered.
    */
    static bool registerModule( carto::rc_ptr<IShaderModule> module,
                                bool replace = false );

    /**
    * \brief Loads the .glsl module files of a directory and of its
    *        sub-directories (see GlslFileModule), and registers them.
    *
    * The \c shaders/modules resource directories (Anatomist and installed
    * plugins) are loaded automatically on first use of the registry; call
    * this for module files stored elsewhere, e.g. in
    * Module::shaderModulesDeclaration(). Files that cannot be read or
    * parsed, and names already registered (unless \p replace), are
    * skipped with a message.
    *
    * \return The number of modules registered.
    */
    static int loadModuleFiles( const std::string & directory,
                                bool replace = false );

    /**
    * \brief Callback called when the set of modules changes: a module
    *        registered, removed, or reloaded from its file.
    */
    typedef std::function<void()> ChangeListener;

    /// Adds a change callback; returns its id, for removeChangeListener().
    static int addChangeListener( ChangeListener listener );
    static void removeChangeListener( int id );

    /**
    * \brief Recompiles the shader programs: empties ShaderProgramCache and
    *        refreshes all the windows, which rebuild their programs.
    *
    * Needed when the code of a module changes (reloaded file); not when the
    * modules of an object change (that changes its program key).
    */
    static void invalidatePrograms();

    /**
    * \name Module file watching
    * The directories given to loadModuleFiles() (including the
    * shaders/modules resource directories) are watched while Anatomist
    * runs: a .glsl file added there is loaded, a modified file is reloaded
    * (a file with errors keeps the previous version), a deleted file
    * removes its module. Programs are then recompiled and listeners
    * notified. These two methods are called by the file watcher.
    */
    //@{
    static void rescanModuleFiles();
    static void reloadModuleFile( const std::string & path );
    //@}

    /**
    * \name Shader template watching
    * Every template file read by dynamicShaderBuilder (main.*.glsl,
    * blend.*.glsl, the templates of plugin objects) is watched: when it is
    * modified, the programs are recompiled (invalidatePrograms()). No
    * listener is notified, since the set of modules does not change.
    * watchTemplateFile() is called by the builder, reloadTemplateFile() by
    * the file watcher.
    */
    //@{
    static void watchTemplateFile( const std::string & path );
    static void reloadTemplateFile( const std::string & path );
    //@}

    /**
    * \brief Removes a module.
    * \return True if a module of that name was registered.
    */
    static bool unregisterModule( const std::string & name );

    /// Returns the module of that name, or null if unknown.
    static carto::rc_ptr<IShaderModule> module( const std::string & name );

    /// Names of all registered modules, optionally of a single kind.
    static std::vector<std::string> moduleNames();
    static std::vector<std::string> moduleNames( ShaderKind kind );

    /**
    * \brief Returns the module instances matching a set of names.
    *
    * \details
    * Modules are returned in name order. This order does not matter for
    * program generation: dynamicShaderBuilder separates the illumination
    * model from the effects and sorts the effects itself.
    * Unknown names are reported with a warning and skipped.
    *
    * \param names Names of the requested modules.
    * \return The matching module instances.
    */
    static std::vector<carto::rc_ptr<IShaderModule> >
    resolve( const std::set<std::string> & names );

    /**
    * \brief Prints all registered modules (debug).
    */
    static void printModules();

  private:
    /**
    * \brief Table of registered modules, created on first call with the
    *        Anatomist modules.
    */
    static std::map<std::string, carto::rc_ptr<IShaderModule> > & modules();
  };
}

#endif