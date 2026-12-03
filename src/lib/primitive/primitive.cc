/* This software and supporting documentation are distributed by
 *     Institut Federatif de Recherche 49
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


#include <anatomist/primitive/primitive.h>
#include <anatomist/primitive/primitiveTypes.h>
#include <anatomist/color/Material.h>
#include <anatomist/window3D/window3D.h>
#include <anatomist/window/glcaps.h>
#include <anatomist/window/glwidgetmanager.h>
#include <anatomist/application/Anatomist.h>
#include <anatomist/object/Object.h>
#include <anatomist/surface/glcomponent.h>
#include <anatomist/surface/glcomponent_internals.h>
#include <qapplication.h>
#include <iostream>
#include <algorithm>
#include <anatomist/surface/IShaderModule.h>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QSurfaceFormat>
#include <QVector2D>
#include <QVector3D>
#include <QVector4D>

// uncomment this to allow lots of output messages about GL lists
//#define ANA_DEBUG_GLLISTS

using namespace anatomist;
using namespace carto;
using namespace std;


namespace
{

  bool makeCurrent()
  {
    if( qApp )
      {
        GLWidgetManager::sharedWidget()->makeCurrent();
        return( true );
      }
    else
      return( false );
  }


  void releaseLists()
  {
    cout << "OpenGL lists cleanup..." << endl;
    set<AObject *>		obj = theAnatomist->getObjects();
    set<AObject *>::iterator	i, e = obj.end();
    GLComponent			*glc;

    for( i=obj.begin(); i!=e; ++i )
      {
        glc = (*i)->glAPI();
        if( glc )
          glc->glGarbageCollector( 0 );
      }
  }

}


GLItem::~GLItem()
{
}


bool GLItem::ghost() const
{
  return _ghost;
}


void GLItem::setGhost( bool x )
{
  _ghost = x;
}

Primitive::Primitive() : GLItem()
{
#ifdef ANA_DEBUG_GLLISTS
  cout << "Primitive::Primitive, this = " << this << endl;
#endif
}


Primitive::~Primitive()
{
#ifdef ANA_DEBUG_GLLISTS
  cout << "Primitive::~Primitive, this = " << this << endl;
#endif
  clear();
}


void Primitive::clear()
{
  list<unsigned>::iterator	i, e=_gll.end();
  GLuint			l;

  makeCurrent();

  for( i=_gll.begin(); i!=e; ++i )
    if( glIsList( *i ) )
      {
	glDeleteLists( *i, 1 );
#ifdef ANA_DEBUG_GLLISTS
	cout << "Primitive: deleted list " << *i << endl;
#endif
      }
    else
      cerr << "Primitive::clear() Bad GL list - " << *i << endl;
  for( i=_tex.begin(), e=_tex.end(); i!=e; ++i )
    if( glIsTexture( *i ) )
      {
        // copy to GLuint in case it's not the same type
        l = *i;
        glDeleteTextures( 1, &l );
#ifdef ANA_DEBUG_GLLISTS
	cout << "Primitive: deleted texture " << l << endl;
#endif
      }
    else
      cerr << "Primitive::clear() Bad texture - " << *i << endl;
}


void Primitive::insertList( unsigned l )
{
#ifdef ANA_DEBUG_GLLISTS
  cout << "Primitive: insertList - " << l << endl;
#endif
  _gll.push_back( l );
}


void Primitive::insertTexture( unsigned l )
{
#ifdef ANA_DEBUG_GLLISTS
  cout << "Primitive: insertTexture - " << l << endl;
#endif
  _tex.push_back( l );
}


void Primitive::deleteList( unsigned l )
{
  list<unsigned>::iterator	i = find( _gll.begin(), _gll.end(), l );
  if( i == _gll.end() )
    {
      cerr << "Primitive::deleteList - " << l << " not found\n";
      return;
    }

  makeCurrent();
  if( glIsList( l ) )
    {
      glDeleteLists( l, 1 );
#ifdef ANA_DEBUG_GLLISTS
      cout << "Primitive::deleteList() " << l << endl;
#endif
    }
  else
    cerr << "Primitive::deleteList() Bad GL list - " << l << endl;
  _gll.erase( i );
}


void Primitive::deleteTexture( unsigned l )
{
  list<unsigned>::iterator	i = find( _tex.begin(), _tex.end(), l );
  GLuint			ul;

  if( i == _tex.end() )
    {
      cerr << "Primitive::deleteTexture - " << l << " not found\n";
      return;
    }
  makeCurrent();
  if( glIsTexture( l ) )
    {
      ul = l;
      glDeleteTextures( 1, &ul );
#ifdef ANA_DEBUG_GLLISTS
      cout << "Primitive: texture deleted - " << l << endl;
#endif
    }
  else
    cerr << "Primitive::deleteTexture - bad GL texture - " << l << endl;
  _tex.erase( i );
}


const list<unsigned> & Primitive::glLists() const
{
  return( _gll );
}


const list<unsigned> & Primitive::textures() const
{
  return( _tex );
}


void Primitive::callList() const
{
  // Draw objects
  list<unsigned>::const_iterator		igl, egl = glLists().end();

  for( igl=glLists().begin(); igl!=egl; ++igl )
    if( glIsList( *igl ) == GL_TRUE )
      {
        glCallList( *igl );
#ifdef ANA_DEBUG_GLLISTS
        cout << "glCallList " << *igl << endl;
#endif
      } else {
      GLenum status = glGetError();
      if( status != GL_NO_ERROR )
	cerr << "Primitive::callList() Bad GL list ! - " << *igl << " "
	     << gluErrorString(status) << endl;
    }
}


GLList::~GLList()
{
  makeCurrent();

#ifdef ANA_DEBUG_GLLISTS
  cout << "delete GLList " << _item << endl;
#endif
  if( glIsList( _item ) )
    {
      glDeleteLists( _item, 1 );
    }
  else
    cerr << "~GLList : Bad GL list - " << _item << endl;
}


void GLList::generate()
{
  if( _item )
    throw logic_error( "BUG: GLList::generate() on an initialized list" );

  makeCurrent();

  _item = glGenLists(1);
  if( !_item )
    {
      GLenum status = glGetError();
      cerr << "GLList::generate() could not allocate OpenGL display list: " 
           << gluErrorString(status) << endl;
      cerr << "cleaning and trying again..." << endl;

      releaseLists();
      _item = glGenLists(1);
      if( !_item )
        {
          GLenum status = glGetError();
          cerr << "GLList::generate() could definitely not allocate OpenGL " 
               << "display list: " << gluErrorString(status) << endl;
        }
    }
#ifdef ANA_DEBUG_GLLISTS
  cout << "GLList::generate() " << _item << " created\n";
#endif
}


void GLList::callList() const
{
  if( glIsList( _item ) == GL_TRUE )
    {
      glCallList( _item );
#ifdef ANA_DEBUG_GLLISTS
      cout << "glCallList " << _item << endl;
#endif
    } else {
    GLenum status = glGetError();
    if( status != GL_NO_ERROR )
      cerr << "GLList::callList() Bad GL list ! - " << _item << " "
	   << gluErrorString(status) << endl;
  }
  
}


GLTexture::~GLTexture()
{
  makeCurrent();

#ifdef ANA_DEBUG_GLLISTS
  cout << "delete GLTexture " << _item << endl;
#endif
  GLuint	l;

  if( glIsTexture( _item ) )
    {
      // copy to GLuint in case it's not the same type
      l = _item;
      glDeleteTextures( 1, &l );
#ifdef ANA_DEBUG_GLLISTS
      cout << "GLTexture deleted - " << l << endl;
#endif
    }
  else
    cerr << "~GLTexture - Bad GL texture - " << _item << endl;
}


void GLTexture::generate()
{
  if( _item )
    throw logic_error( "BUG: GLTexture::generate() on an initialized texture " 
                       "name: " );
  GLuint	tex;
  makeCurrent();

  glGenTextures(1, &tex );
  _item = tex;
  if( !tex )
    {
      GLenum status = glGetError();
      cerr << "GLTexture::generate() could not allocate OpenGL texture name: " 
           << gluErrorString(status) << endl;
      cerr << "cleaning and trying again..." << endl;

      releaseLists();
      glGenTextures( 1, &tex );
      _item = tex;
      if( !_item )
        {
          GLenum status = glGetError();
          cerr << "GLList::generate() could definitely not allocate OpenGL " 
               << "texture name: " << gluErrorString(status) << endl;
        }
    }
#ifdef ANA_DEBUG_GLLISTS
  cout << "GLTexture - generated " << _item << endl;
#endif
}


void GLTexture::callList() const
{
  // do nothing: texture objects are not callable
}

GLBindShader::~GLBindShader()
{
  // do nothing
}

void GLBindShader::callList() const
{
  GLenum status;
  status = glGetError();
  if( status != GL_NO_ERROR )
    cerr << "GLBindShader::callList() Previous OpenGL error before binding shader ! - "
         << gluErrorString(status) << endl; 

  GLint currentProgram = 0;
  glGetIntegerv(GL_CURRENT_PROGRAM, &currentProgram);
  if(currentProgram == (GLint)_shaderProgram->programId())
    return;
  if(!_shaderProgram->isLinked())
  {
    if(!_shaderProgram->link())
    {
      std::cerr << "Error linking shader program: " << _shaderProgram->log().toStdString() << std::endl;
      return;
    }
  }
  _shaderProgram->bind();
  status = glGetError();
  if( status != GL_NO_ERROR )
    cerr << "GLBindShader::callList() Could not bind shader program ! - "
         << gluErrorString(status) << endl;
}

GLReleaseShader::~GLReleaseShader()
{
 // do nothing
}

void GLReleaseShader::callList() const
{
  QOpenGLContext *ctx = QOpenGLContext::currentContext();
  if(!ctx)
      return;
  
  while(glGetError() != GL_NO_ERROR){}; //Jordan 
  
  QSurfaceFormat fmt = ctx->format();
  if(fmt.profile() != QSurfaceFormat::CompatibilityProfile)
  {
      // In core profile, glUseProgram(0) is invalid
      return;
  }

  if(!_shaderProgram)
    return;

  _shaderProgram->release();
  GLenum status = glGetError();
  if( status != GL_NO_ERROR )
    cerr << "GLReleaseShader::callList() Could not release shader program ! - "
         << gluErrorString(status) << endl;
}

GLSceneUniforms::~GLSceneUniforms()
{
  // do nothing
}

void GLSceneUniforms::callList() const
{
  if(!_shader || !_scene)
    {
      std::cout << "GLSceneUniforms::callList() No shader or scene !" << std::endl;
      return;
    }

  GLint isSelectionPassLoc = _shader->uniformLocation("u_isSelectionPass");
  if(isSelectionPassLoc >= 0)
  {
    _shader->setUniformValue(isSelectionPassLoc, _scene->isSelectionPass());
  }

  GLint activeClipPlanesLoc = _shader->uniformLocation("u_activeClipPlanes");
  if(activeClipPlanesLoc >= 0)
  {
    int activeClipPlanes = _scene->clipState().activePlanes;
    _shader->setUniformValue(activeClipPlanesLoc, activeClipPlanes);
  }

  GLfloat mv[16];
  glGetFloatv(GL_MODELVIEW_MATRIX, mv);
  QMatrix4x4 modelView(mv);
  modelView = modelView.transposed();
  QMatrix4x4 mvInvT = modelView.inverted().transposed();

  if(_scene->clipState().activePlanes >= 1)
  {
    QVector4D plane(
      _scene->clipState().plane0[0],
      _scene->clipState().plane0[1],
      _scene->clipState().plane0[2],
      _scene->clipState().plane0[3]
    );
    QVector4D planeEye = mvInvT * plane;
    int clipPlane0Loc = _shader->uniformLocation("u_clipPlane0");
    if(clipPlane0Loc >= 0)
      _shader->setUniformValue(clipPlane0Loc, planeEye);
  }

  if(_scene->clipState().activePlanes >= 2)
  {
    QVector4D plane(
      _scene->clipState().plane1[0],
      _scene->clipState().plane1[1],
      _scene->clipState().plane1[2],
      _scene->clipState().plane1[3]
    );
    QVector4D planeEye = mvInvT * plane;
    int clipPlane1Loc = _shader->uniformLocation("u_clipPlane1");
    if(clipPlane1Loc >= 0)
      _shader->setUniformValue(clipPlane1Loc, planeEye);
  }

  GLint flatShadingLoc = _shader->uniformLocation("u_flatShading");
  if(flatShadingLoc >= 0)
  {
    _shader->setUniformValue(flatShadingLoc, _scene->isFlatShading());
  }

  GLint outlinedRenderingLoc = _shader->uniformLocation("u_isOutlinedRendering");
  if(outlinedRenderingLoc >= 0)
  {
    _shader->setUniformValue(outlinedRenderingLoc, _scene->isOutlinedRendering());
  }

  GLint hasFogLoc = _shader->uniformLocation("u_hasFog");
  if(hasFogLoc >= 0)
  {
    bool hasFog = _scene->fogParameters().hasFog;
    _shader->setUniformValue(hasFogLoc, hasFog);
    if(hasFog)
    {
      GLint fogDensityLoc = _shader->uniformLocation("u_fogDensity");
      if(fogDensityLoc >= 0)
        _shader->setUniformValue(fogDensityLoc, _scene->fogParameters().fogDensity);
      GLint fogColorLoc = _shader->uniformLocation("u_fogColor");
      if(fogColorLoc >= 0)
        _shader->setUniformValue(fogColorLoc, QVector4D(
          _scene->fogParameters().fogColor[0],
          _scene->fogParameters().fogColor[1],
          _scene->fogParameters().fogColor[2],
          _scene->fogParameters().fogColor[3]
        ));
    }
  }

  if(_module)
  {
    // parameters of a window effect first: setupSceneUniforms() may
    // override them
    updateWindowParameterUniforms();
    _module->setupSceneUniforms(*_shader, *_scene);
  }
  GLenum status = glGetError();
  if( status != GL_NO_ERROR )
    cerr << "GLSceneUniforms::callList() Could not set scene uniforms ! - "
          << gluErrorString(status) << endl;

    
}

GLObjectUniforms::GLObjectUniforms(carto::rc_ptr<IShaderModule> shaderModule, carto::rc_ptr<QOpenGLShaderProgram> glShader, AObject* obj, const std::vector<Point4df> & objectClipPlanes, unsigned drawIndex, carto::rc_ptr<ViewState> viewState, bool firstOfObject) : GLItem(),_module(shaderModule), _shader(glShader), _obj(obj), _objectClipPlanes(objectClipPlanes), _drawIndex(drawIndex), _viewState(viewState), _firstOfObject(firstOfObject)
{
  _glObj = obj->glAPI();
}


GLObjectUniforms::~GLObjectUniforms()
{
  // do nothing
}

void GLObjectUniforms::updateObjectClipUniforms() const
{
  unsigned nb = std::min( (unsigned) _objectClipPlanes.size(), (unsigned) 6); // MaxObjectClipPlanes : jordan to modify according to renderContext

  GLint nbLoc = _shader->uniformLocation( "u_nbObjectClipPlanes" );
  if( nbLoc >= 0 )
    _shader->setUniformValue( nbLoc, (GLint) nb );

  if( nb == 0 )
    return;

  GLint planesLoc = _shader->uniformLocation( "u_objectClipPlanes" );
  if( planesLoc < 0 )
    return;

  GLfloat mv[16];
  glGetFloatv( GL_MODELVIEW_MATRIX, mv );
  QMatrix4x4 modelView( mv );
  modelView = modelView.transposed();
  QMatrix4x4 mvInvT = modelView.inverted().transposed();

  std::vector<QVector4D> planesEye( nb );
  for( unsigned i = 0; i < nb; ++i )
  {
    const Point4df & p = _objectClipPlanes[i];
    planesEye[i] = mvInvT * QVector4D( p[0], p[1], p[2], p[3] );
  }
  _shader->setUniformValueArray( planesLoc, planesEye.data(), (int) nb );
}

void GLObjectUniforms::callList() const
{
  if(!_shader || !_obj)
  {
    std::cerr << "GLObjectUniforms::callList() No shader or GL object !" << std::endl;
    return;
  }
  if(!QOpenGLContext::currentContext())
  {
      std::cerr << "GLObjectUniforms::callList() No current GL context !" << std::endl;
      return;
  }

  // once per object: the items of the other modules of the object use the
  // same program, the generic uniforms are already set
  if( _firstOfObject )
  {
    textureunits::resetAllocation();
    updateGenericUniforms();
  }

  if(_module)
  {
    // declared parameters first: setupObjectUniforms() may override them
    updateParameterUniforms();
    _module->setupObjectUniforms(*_shader, *_glObj);
  }
}


void GLObjectUniforms::updateGenericUniforms() const
{
  QOpenGLContext *ctx = QOpenGLContext::currentContext();

  // the "no lighting" vertex attribute is GL state: a previous object that
  // set it and did not reset it would leave this one unlit
  ctx->functions()->glVertexAttrib1f( shaderattributes::Unlit, 0.f );

  // view the object is drawn in, given by RenderContext; a default one if
  // none (GLObjectUniforms built elsewhere)
  ViewState defaultVs;
  const ViewState & vs = _viewState.isNull() ? defaultVs : *_viewState;
  const unsigned maxSamplers = 8;

  UniformsLocations locations;
  TexturesData texturesData;

  getUniformsLocations(locations);
  getTexturesData(vs, maxSamplers, texturesData);

  updateTextureUniforms(locations, texturesData, maxSamplers);

  updateObjectClipUniforms();

  /* Always sent, with defaults when the object has no material: uniform
     values belong to the program, which is shared by every object with the
     same modules, so a skipped uniform would keep the previous object's
     value. */
  const Material *mat = _glObj->glMaterial();

  GLint colorNormalsLoc = _shader->uniformLocation( "u_colorNormals" );
  if( colorNormalsLoc >= 0 )
  {
    bool colorNormals
      = mat && mat->renderProperty( Material::ShaderColorNormals ) > 0;
    _shader->setUniformValue( colorNormalsLoc, colorNormals );
  }

  GLint lightingEnabledLoc = _shader->uniformLocation( "u_lightingEnabled" );
  if( lightingEnabledLoc >= 0 )
  {
    // -1 (default) and 1 mean lit, 0 means unlit; no material: lit
    bool lighting = !mat || mat->renderProperty( Material::RenderLighting ) != 0;
    _shader->setUniformValue( lightingEnabledLoc, lighting );
  }

  updateMaterialUniforms( mat );

  GLint drawIndexLoc = _shader->uniformLocation( "u_drawIndex" );
  if( drawIndexLoc >= 0 )
    _shader->setUniformValue( drawIndexLoc, (GLint) _drawIndex );

  _obj->glAPI()->updateObjectUniforms(_shader.get(), vs);
}


namespace anatomist
{
  namespace textureunits
  {
    namespace
    {
      int nextFree = FirstPlugin;
    }

    int allocate()
    {
      if( nextFree > LastPlugin )
      {
        static bool warned = false;
        if( !warned )
          std::cerr << "anatomist::textureunits::allocate(): no free texture "
                       "unit left for this object (" << FirstPlugin << " to "
                    << LastPlugin << " used)" << std::endl;
        warned = true;
        return -1;
      }
      return nextFree++;
    }

    void resetAllocation()
    {
      nextFree = FirstPlugin;
    }
  }
}

namespace
{
  /// sets the uniform of one module parameter, from its float values
  void setParameterUniform( QOpenGLShaderProgram & shader,
                            const std::string & module,
                            const ShaderParameter & p,
                            std::vector<float> v )
  {
    GLint loc = shader.uniformLocation(
      ShaderParameter::uniformName( module, p.name ).c_str() );
    if( loc < 0 )
      return;   // not used by the shader (removed by the compiler)
    v.resize( ShaderParameter::components( p.type ), 0.f );

    switch( p.type )
    {
      case ShaderParameter::Float:
        shader.setUniformValue( loc, (GLfloat) v[0] );
        break;
      case ShaderParameter::Int:
      case ShaderParameter::Bool:   // GLSL bools are set as ints
        shader.setUniformValue( loc, (GLint) v[0] );
        break;
      case ShaderParameter::Vec2:
        shader.setUniformValue( loc, QVector2D( v[0], v[1] ) );
        break;
      case ShaderParameter::Vec3:
        shader.setUniformValue( loc, QVector3D( v[0], v[1], v[2] ) );
        break;
      case ShaderParameter::Vec4:
      case ShaderParameter::Color:
        shader.setUniformValue( loc, QVector4D( v[0], v[1], v[2], v[3] ) );
        break;
    }
  }
}


/* Sends the object material to every program, whatever its modules:
   any illumination model or effect, in C++ or in a .glsl file, can read
   it. The uniforms are declared in main.fs.glsl. Programs without some of
   them (complete plugin programs, or unused uniforms removed by the GLSL
   compiler) are skipped: uniformLocation() returns -1. */
void GLObjectUniforms::updateMaterialUniforms( const Material *mat ) const
{
  GLint loc = _shader->uniformLocation( "u_materialAmbient" );
  if( loc >= 0 )
  {
    if( mat )
      _shader->setUniformValue( loc, mat->Ambient( 0 ), mat->Ambient( 1 ),
                                mat->Ambient( 2 ), mat->Ambient( 3 ) );
    else
      _shader->setUniformValue( loc, 1.f, 1.f, 1.f, 1.f );
  }

  loc = _shader->uniformLocation( "u_materialDiffuse" );
  if( loc >= 0 )
  {
    if( mat )
      _shader->setUniformValue( loc, mat->Diffuse( 0 ), mat->Diffuse( 1 ),
                                mat->Diffuse( 2 ), mat->Diffuse( 3 ) );
    else
      _shader->setUniformValue( loc, 1.f, 1.f, 1.f, 1.f );
  }

  loc = _shader->uniformLocation( "u_materialSpecular" );
  if( loc >= 0 )
  {
    if( mat )
      _shader->setUniformValue( loc, mat->Specular( 0 ), mat->Specular( 1 ),
                                mat->Specular( 2 ), mat->Specular( 3 ) );
    else
      _shader->setUniformValue( loc, 0.f, 0.f, 0.f, 1.f );
  }

  loc = _shader->uniformLocation( "u_materialShininess" );
  if( loc >= 0 )
    _shader->setUniformValue( loc, mat ? mat->Shininess() : 20.f );

  loc = _shader->uniformLocation( "u_normalIsDirection" );
  if( loc >= 0 )
    _shader->setUniformValue(
      loc, mat && mat->renderProperty( Material::NormalIsDirection ) > 0 );
}


void GLObjectUniforms::updateParameterUniforms() const
{
  const std::string moduleName = _module->name();

  /* a module the object does not carry comes from the window (window
     effect): its parameters are the window's, set by GLSceneUniforms.
     A module carried by the object uses the object's values. */
  if( _glObj->shaderModules().count( moduleName ) == 0 )
    return;

  for( const ShaderParameter & p : _module->parameters() )
    // value of this object, or the default one
    setParameterUniform( *_shader, moduleName, p,
                         _glObj->shaderParameter( moduleName, p.name ) );
}


void GLSceneUniforms::updateWindowParameterUniforms() const
{
  const std::string moduleName = _module->name();
  if( _scene->windowShaderModules().count( moduleName ) == 0 )
    return;   // not a window effect: per-object values, see GLObjectUniforms

  for( const ShaderParameter & p : _module->parameters() )
    // value of this window, or the default one
    setParameterUniform( *_shader, moduleName, p,
                         _scene->windowShaderParameter( moduleName, p.name ) );
}

void GLObjectUniforms::getUniformsLocations(UniformsLocations & locations) const
{
  if(!_shader)
    return;

  locations.hasTexture = _shader->uniformLocation("u_hasTexture");
  locations.textureDim = _shader->uniformLocation("u_textureDim[0]");
  locations.texModes =  _shader->uniformLocation("u_texEnvMode[0]");

  locations.texture[0] = _shader->uniformLocation("u_texture1D[0]");
  locations.texture[1] = _shader->uniformLocation("u_texture2D[0]");
  locations.texture[2] = _shader->uniformLocation("u_texture3D[0]");

  locations.nbTexture[0] = _shader->uniformLocation("u_nbTexture1D");
  locations.nbTexture[1] = _shader->uniformLocation("u_nbTexture2D");
  locations.nbTexture[2] = _shader->uniformLocation("u_nbTexture3D");
}

void GLObjectUniforms::getTexturesData(const ViewState& vs, const unsigned maxSampler, TexturesData & data) const
{
  data.nbTexture = _glObj->glNumTextures( vs );

  auto texEnvInfo = _glObj->glEffectiveTexInfo( vs );

  auto used_tex_units = _glObj->glUsedTexUnits( vs );

  for(auto& [texUnit,dim] : used_tex_units)
  {    
    switch( dim)
    {
      case 1: 
        data.texUnits1D.push_back(texUnit);
        data.usedUnits.insert( texUnit );
        data.texModes.push_back( texEnvInfo[texUnit].mode );
        data.textureDim.push_back(dim);
        break;
      case 2:
        data.texUnits2D.push_back(texUnit);
        data.usedUnits.insert( texUnit );
        data.texModes.push_back( texEnvInfo[texUnit].mode );
        data.textureDim.push_back(dim);
        break;
      case 3:
        data.texUnits3D.push_back(texUnit);
        data.usedUnits.insert( texUnit );
        data.texModes.push_back( texEnvInfo[texUnit].mode );
        data.textureDim.push_back(dim);
        break;
      default:
        cerr << "GLObjectUniforms::getTexturesData() Unsupported texture dimension "<< dim << endl;
        break;
    }
  }

  if(data.texUnits1D.size() > maxSampler)
  {
    cerr << "GLObjectUniforms::getTexturesData() Too many 1D textures (" << data.texUnits1D.size() << "), max is " << maxSampler << endl;
    data.texUnits1D.resize(maxSampler);
  }

  if(data.texUnits2D.size() > maxSampler)
  {
    cerr << "GLObjectUniforms::getTexturesData() Too many 2D textures (" << data.texUnits2D.size() << "), max is " << maxSampler << endl;
    data.texUnits2D.resize(maxSampler);
  }

  if(data.texUnits3D.size() > maxSampler)
  {
    cerr << "GLObjectUniforms::getTexturesData() Too many 3D textures (" << data.texUnits3D.size() << "), max is " << maxSampler << endl;
    data.texUnits3D.resize(maxSampler);
  }
}

void GLObjectUniforms::updateTextureUniforms(const UniformsLocations& locations,TexturesData& data, const unsigned maxSamplers) const
{
  if(locations.hasTexture >= 0)
    _shader->setUniformValue(locations.hasTexture, data.nbTexture>0);

  if(locations.textureDim >= 0)
  _shader->setUniformValueArray(locations.textureDim, &data.textureDim[0], (int) data.textureDim.size());

  if(locations.nbTexture[0] >=0)
    _shader->setUniformValue(locations.nbTexture[0], (int) data.texUnits1D.size());
  if(locations.nbTexture[1] >=0)
    _shader->setUniformValue(locations.nbTexture[1], (int) data.texUnits2D.size());
  if(locations.nbTexture[2] >=0)
    _shader->setUniformValue(locations.nbTexture[2], (int) data.texUnits3D.size());

  auto fillWithFreeUnit = [&](std::vector<GLint>& v)
  {
    unsigned freeUnit = 0;
    if(!data.usedUnits.empty())
      freeUnit = *data.usedUnits.rbegin() + 1;
    while(v.size() < maxSamplers)
    {
      v.push_back(freeUnit);
    }
    data.usedUnits.insert(freeUnit);
  };

  if(!data.texUnits1D.empty())
  {
    int location = _shader->uniformLocation("u_paletteTexUnit");
    if(location >= 0)
      _shader->setUniformValue(location, (int) data.texUnits1D[0]);
  }

  fillWithFreeUnit(data.texUnits1D);
  fillWithFreeUnit(data.texUnits2D);
  fillWithFreeUnit(data.texUnits3D);

  if(locations.texture[0] >= 0)
    _shader->setUniformValueArray(locations.texture[0], &data.texUnits1D[0], (int) data.texUnits1D.size());
  if(locations.texture[1] >= 0)
    _shader->setUniformValueArray(locations.texture[1], &data.texUnits2D[0], (int) data.texUnits2D.size());
  if(locations.texture[2] >= 0)
    _shader->setUniformValueArray(locations.texture[2], &data.texUnits3D[0], (int) data.texUnits3D.size());




  while(data.texModes.size() < maxSamplers)
    data.texModes.push_back(-1);
  if(locations.texModes >=0)
    _shader->setUniformValueArray(locations.texModes, &data.texModes[0], (int) data.texModes.size());
}

GLItemList::~GLItemList()
{
}


void GLItemList::callList() const
{
  list<RefGLItem>::const_iterator	i, e = items.end();
  for( i=items.begin(); i!=e; ++i )
    (*i)->callList();
}


GLNoExecItemList::~GLNoExecItemList()
{
}


