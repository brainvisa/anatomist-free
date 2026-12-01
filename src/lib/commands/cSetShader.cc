#include <anatomist/commands/cSetShader.h>
#include <anatomist/object/Object.h>
#include <anatomist/mobject/MObject.h>
#include <anatomist/application/Anatomist.h>
#include <anatomist/processor/Registry.h>
#include <anatomist/processor/unserializer.h>
#include <anatomist/processor/Serializer.h>
#include <anatomist/processor/context.h>
#include <anatomist/surface/glcomponent.h>
#include <cartobase/object/syntax.h>
#include <cartobase/object/object.h>
#include <graph/tree/tree.h>

using namespace anatomist;
using namespace carto;
using namespace std;


SetShaderCommand::SetShaderCommand( const set<AObject *> & obj,
                                    const vector<string> & modules,
                                    bool setModules,
                                    const vector<string> & addModules,
                                    const vector<string> & removeModules,
                                    const Parameters & parameters )
  : RegularCommand(), _obj( obj ), _modules( modules ),
    _setModules( setModules ), _addModules( addModules ),
    _removeModules( removeModules ), _parameters( parameters )
{
}


SetShaderCommand::~SetShaderCommand()
{
}


bool SetShaderCommand::initSyntax()
{
  SyntaxSet ss;
  Syntax    & s = ss[ "SetShader" ];

  s[ "objects"        ] = Semantic( "int_vector", true );
  s[ "modules"        ] = Semantic( "string_vector" );
  s[ "add_modules"    ] = Semantic( "string_vector" );
  s[ "remove_modules" ] = Semantic( "string_vector" );
  s[ "parameters"     ] = Semantic( "dictionary" );

  Registry::instance()->add( "SetShader", &read, ss );
  return true;
}


namespace
{
  void addWithDescendants( AObject *o, set<AObject *> & out )
  {
    if( !o || !out.insert( o ).second )
      return;  // already there: an object may be in several MObjects
    MObject *mo = dynamic_cast<MObject *>( o );
    if( mo )
      for( MObject::iterator i = mo->begin(), e = mo->end(); i != e; ++i )
        addWithDescendants( *i, out );
  }
}


set<AObject *> SetShaderCommand::shaderTargets( const set<AObject *> & objects )
{
  set<AObject *> out;
  for( AObject *o : objects )
    addWithDescendants( o, out );
  return out;
}


void SetShaderCommand::doit()
{
  for( AObject *o : shaderTargets( _obj ) )
  {
    if( !theAnatomist->hasObject( o ) )
      continue;
    GLComponent *glc = o->glAPI();
    if( !glc )
      continue;

    if( _setModules )
      glc->setShaderModules( set<string>( _modules.begin(), _modules.end() ) );
    for( const string & m : _addModules )
      glc->addShaderModule( m );
    for( const string & m : _removeModules )
      glc->removeShaderModule( m );

    for( const auto & module : _parameters )
      for( const auto & param : module.second )
      {
        if( param.second.empty() )
          glc->resetShaderParameter( module.first, param.first );
        else
          glc->setShaderParameter( module.first, param.first, param.second );
      }

    o->setChanged();
    o->notifyObservers( this );
  }
}


namespace
{
  /// Reads a number or a list of numbers into a float vector.
  vector<float> floatValues( const Object & value )
  {
    vector<float> values;
    if( value.isNull() )
      return values;
    if( value->isIterable() && !value->isString() )
    {
      Object it = value->objectIterator();
      for( ; it->isValid(); it->next() )
        values.push_back( (float) it->currentValue()->getScalar() );
    }
    else
      values.push_back( (float) value->getScalar() );
    return values;
  }
}


Command* SetShaderCommand::read( const Tree & com, CommandContext* context )
{
  vector<int> obj;
  set<AObject *> objL;

  if( !com.getProperty( "objects", obj ) )
    return 0;

  for( int id : obj )
  {
    void *ptr = context->unserial->pointer( id, "AObject" );
    if( ptr )
      objL.insert( (AObject *) ptr );
    else
    {
      cerr << "object id " << id << " not found\n";
      return 0;
    }
  }

  vector<string> modules, addModules, removeModules;
  bool setModules = com.getProperty( "modules", modules );
  com.getProperty( "add_modules", addModules );
  com.getProperty( "remove_modules", removeModules );

  // parameters: { module: { parameter: [ values ] } }
  Parameters parameters;
  Object params;
  if( com.getProperty( "parameters", params ) && !params.isNull() )
    try
    {
      Object im = params->objectIterator();
      for( ; im->isValid(); im->next() )
      {
        Object mparams = im->currentValue();
        Object ip = mparams->objectIterator();
        for( ; ip->isValid(); ip->next() )
          parameters[ im->key() ][ ip->key() ]
            = floatValues( ip->currentValue() );
      }
    }
    catch( exception & e )
    {
      cerr << "SetShader: invalid parameters: " << e.what() << endl;
      return 0;
    }

  return new SetShaderCommand( objL, modules, setModules, addModules,
                               removeModules, parameters );
}


void SetShaderCommand::write( Tree & com, Serializer* ser ) const
{
  Tree *t = new Tree( true, name() );

  vector<int> obj;
  for( AObject *o : _obj )
    obj.push_back( ser->serialize( o ) );
  t->setProperty( "objects", obj );

  if( _setModules )
    t->setProperty( "modules", _modules );
  if( !_addModules.empty() )
    t->setProperty( "add_modules", _addModules );
  if( !_removeModules.empty() )
    t->setProperty( "remove_modules", _removeModules );

  if( !_parameters.empty() )
  {
    Object params = Object::value( Dictionary() );
    for( const auto & module : _parameters )
    {
      Object mparams = Object::value( Dictionary() );
      for( const auto & param : module.second )
        mparams->setProperty( param.first, param.second );
      params->setProperty( module.first, mparams );
    }
    t->setProperty( "parameters", params );
  }

  com.insert( t );
}