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


#ifndef ANATOMIST_SURFACE_SHADERMODULEREGISTRY_H
#define ANATOMIST_SURFACE_SHADERMODULEREGISTRY_H

#include <anatomist/surface/shaderTypes.h>
#include <anatomist/surface/IShaderModule.h>
#include <cartobase/smart/rcptr.h>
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