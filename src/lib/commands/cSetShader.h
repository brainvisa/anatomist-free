#ifndef ANATOMIST_COMMANDS_CSETSHADER_H
#define ANATOMIST_COMMANDS_CSETSHADER_H


#include <anatomist/processor/Command.h>
#include <map>
#include <set>
#include <string>
#include <vector>


namespace anatomist
{

  class AObject;


  /** Sets the shader modules of objects, and the values of their
      parameters (see IShaderModule, ShaderParameter).

      Syntax (all keys but "objects" are optional):
      \code
      SetShader
        objects:        [ ids ]
        modules:        [ names ]      # replaces the whole module list
        add_modules:    [ names ]
        remove_modules: [ names ]
        parameters:     { module: { parameter: [ values ] } }
      \endcode
      Modules are changed first (set, then add, then remove), then
      parameters. An empty value list resets a parameter to its default.
  */
  class SetShaderCommand : public RegularCommand
  {
  public:
    typedef std::map<std::string,
                     std::map<std::string, std::vector<float> > > Parameters;

    SetShaderCommand( const std::set<AObject *> & obj,
                      const std::vector<std::string> & modules
                        = std::vector<std::string>(),
                      bool setModules = false,
                      const std::vector<std::string> & addModules
                        = std::vector<std::string>(),
                      const std::vector<std::string> & removeModules
                        = std::vector<std::string>(),
                      const Parameters & parameters = Parameters() );
    virtual ~SetShaderCommand();

    virtual std::string name() const { return "SetShader"; }

    /** Objects whose shader settings must change when \p objects are
        changed: the objects themselves and, recursively, all the objects
        contained in the MObjects among them (a list, a graph or a group draws
        each child with the child's own shader modules). */
    static std::set<AObject *>
    shaderTargets( const std::set<AObject *> & objects );
    virtual void write( Tree & com, Serializer* ser ) const;

  protected:
    virtual void doit();

  private:
    std::set<AObject *>       _obj;
    std::vector<std::string>  _modules;
    bool                      _setModules;
    std::vector<std::string>  _addModules;
    std::vector<std::string>  _removeModules;
    Parameters                _parameters;

    friend class StdModule;
    static Command* read( const Tree & com, CommandContext* context );
    static bool initSyntax();
  };

}


#endif