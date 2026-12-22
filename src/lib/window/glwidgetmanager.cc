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


#include <anatomist/window/glcaps.h>
#include <anatomist/window/glwidgetmanager.h>
#include <anatomist/application/fileDialog.h>
#include <qimage.h>
#include <qstringlist.h>
#include <qtimer.h>
#include <map>
#include <anatomist/controler/controlswitch.h>
#ifndef ANA_USE_QOPENGLWIDGET
#include <anatomist/window/glcontext.h>
#endif
#include <anatomist/reference/Transformation.h>
#include <aims/resampling/quaternion.h>
#include <cartobase/type/string_conversion.h>
#include <cartobase/stream/fileutil.h>
#include <qapplication.h>
#include <QImageWriter>
#include <qfiledialog.h>
#include <iostream>
#include <anatomist/primitive/primitive.h>
#include <anatomist/window3D/window3D.h>
#include <anatomist/window/viewstate.h>
#include <QGraphicsView>
#include <QSysInfo>
#include <QLineEdit>
#include <QIntValidator>
#include <QWindow>
#include <algorithm>

#include <cartobase/config/paths.h>
#include <anatomist/surface/shaderProgramCache.h>
#include <anatomist/surface/shaderModuleRegistry.h>
#include <anatomist/surface/shaderTypes.h>
#include <QOpenGLTexture>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFramebufferObjectFormat>

#ifdef ANA_USE_QOPENGLWIDGET
#include <QOpenGLWidget>
#include <QOpenGLContext>

// Declared in <QtGui/private/qopenglcontext_p.h> which
// is not part of the API
extern void qt_gl_set_global_share_context(QOpenGLContext *context);
#endif


namespace Qt
{
}
using namespace Qt;
using namespace anatomist;
using namespace aims;
using namespace carto;
using namespace std;


#ifdef ANA_USE_QOPENGLWIDGET
QOpenGLWidget* GLWidgetManager::sharedWidget()
{
  static QOpenGLWidget *w = 0;
  if ( !w )
  {
    // Create global shared context
    QOpenGLContext* context = new QOpenGLContext();
    context->setFormat( QSurfaceFormat::defaultFormat() );
    context->create();
    qt_gl_set_global_share_context( context );
    // Create widget
    w = new QOpenGLWidget();
    // Required to initialize the QOpenGLWidget context otherwise
    // a call to GLWidgetManager::sharedWidget()->makeCurrent()
    // won't have any effect (w->context() is null until w->show() is called)
    w->setGeometry( 0, 0, 1, 1 );
    w->show();
    w->hide();
  }
  return w;
}
#else
QGLWidget* GLWidgetManager::sharedWidget()
{
  static QGLWidget *w = 0;
  return  w ? w : w = new GLWidget( 0, "ref GLWidget" );
}
#endif


GLWidgetManager_Private_QObject::GLWidgetManager_Private_QObject(
    QObject* parent, GLWidgetManager* man )
  : QObject( parent ), _manager( man )
{
}


GLWidgetManager_Private_QObject::~GLWidgetManager_Private_QObject()
{
}


void GLWidgetManager_Private_QObject::updateZBuffer()
{
  _manager->updateZBuffer();
}


void GLWidgetManager_Private_QObject::saveContents()
{
  _manager->saveContents();
}


void GLWidgetManager_Private_QObject::saveContentsWithCustomSize()
{
  _manager->saveContentsWithCustomSize();
}


void GLWidgetManager_Private_QObject::recordStart()
{
  _manager->recordStart();
}


void GLWidgetManager_Private_QObject::recordStartWithCustomSize()
{
  _manager->recordStartWithCustomSize();
}


void GLWidgetManager_Private_QObject::recordStop()
{
  _manager->recordStop();
}


// ---------

struct GLWidgetManager::Private
{
  Private();
  void buildRotationMatrix();
  void setAutoCenter();
  void setWindowExtrema();

#ifdef ANA_USE_QOPENGLWIDGET
  QOpenGLWidget         *glwidget;
#else
  QGLWidget             *glwidget;
#endif
  Point3df		bmino;
  Point3df		bmaxo;
  Point3df		bminw;
  Point3df		bmaxw;
  Point3df		center;
  GLuint		light;
  QString		recordBaseName;
  QString		recordFormat;
  QString		recordSuffix;
  bool			record;
  unsigned		recIndex;
  QSize			prefSize;
  QSize			minSizeHint;
  float			zoom;
  Quaternion		quaternion;
  AimsVector<float,16>	rotation;
  bool			invertX;
  bool			invertY;
  bool			invertZ;
  bool			perspective;
  bool                  perspectiveAutoFarPlane;
  float                 perspectiveAngle;
  float                 perspectiveFarPlane;
  float                 perspectiveMaxPlaneRatio;
  float                 perspectiveNearPlaneRatio;
  bool			autocenter;
  int			otherbuffers;
  // depth peeling stuff
  bool			hastransparent;
  bool			depthpeelallowed;
  //
  bool			texunits;
  bool			zbufready;
  QTimer		*zbuftimer;
  bool			rgbbufready;
  int			lastkeypress_for_qt_bug;
  GLWidgetManager       *righteye;
  GLWidgetManager       *lefteye;
  GLWidgetManager_Private_QObject *qobject;
  bool                  transparentBackground;
  unsigned char         backgroundAlpha;

  vector<GLubyte> backBufferTexture;
  int mouseX;
  int mouseY;
  bool resized;
  bool saveInProgress;
  bool cameraChanged;
  int recordWidth;
  int recordHeight;

  bool useDepthPeeling;
  // window shader effects (depth peeling, fog, plugin effects), and the
  // values of their parameters: module -> parameter -> values
  std::set<std::string> windowModules;
  std::map<std::string, std::map<std::string, std::vector<float> > >
    windowParameters;
  // window defaults of these parameters (setWindowShaderParameterDefault())
  std::map<std::string, std::map<std::string, std::vector<float> > >
    windowParameterDefaults;
  std::vector<QOpenGLFramebufferObject*> fbos;
  std::vector<QOpenGLTexture*> depthTextures;
  std::vector<QOpenGLTexture*> keyTextures;
  std::vector<QOpenGLTexture*> colorTextures;
  int nbLayers;
  int currentLayer;
  GLuint peelTargetFbo;
  GLint peelViewport[4];
  GLuint fullScreenQuadList;
  int depthPeelingUnitTexture;
  ClipPlaneState clipState;
  bool isFlatShading;
  bool isOutlinedRendering;
  bool uniformOutlinedRendering;
  FogParameters fogParameters;


#ifdef ANA_USE_QOPENGLWIDGET
  GLuint    z_framebuffer;
  GLuint    z_renderbuffer;
  GLuint    select_renderbuffer;
  bool      isSelectionPass;
#endif
};


GLWidgetManager::Private::Private()
  : glwidget( 0 ), bmino( 0, 0, 0 ), bmaxo( 1, 1, 1 ), bminw( 0, 0, 0 ),
    bmaxw( 1, 1, 1 ),
    center( 0, 0, 0 ), light( 0 ), record( false ), 
    recIndex( 0 ), prefSize( 384, 384 ), zoom( 1 ), 
    quaternion( 1./::sqrt(2), 0, 0, 1./::sqrt(2) ), 
    invertX( false ), 
    invertY( false ), invertZ( true ), perspective( false ),
    perspectiveAutoFarPlane( true ), perspectiveAngle( 45.f ),
    perspectiveFarPlane( 200.f ), perspectiveMaxPlaneRatio( 0.01f ),
    perspectiveNearPlaneRatio( 0.01f ),
    autocenter( true ), otherbuffers( 1 ), 
    hastransparent( false ), depthpeelallowed( true ),
    texunits( 1 ), zbufready( false ), zbuftimer( 0 ),
    rgbbufready( false ), 
    lastkeypress_for_qt_bug( 0 ), righteye( 0 ), lefteye( 0 ),
    qobject( 0 ),
    transparentBackground( true ), backgroundAlpha( 128 ),
    mouseX( 0 ), mouseY( 0 ), resized(false), saveInProgress( false ),
    cameraChanged( true ), recordWidth( 0 ), recordHeight( 0 ), useDepthPeeling(false), nbLayers(8),
    currentLayer(0), peelTargetFbo(0) ,fullScreenQuadList(0), depthPeelingUnitTexture( textureunits::DepthPeeling ), isSelectionPass(false), isFlatShading(false), isOutlinedRendering(false), uniformOutlinedRendering(false)
#ifdef ANA_USE_QOPENGLWIDGET
    ,
    z_framebuffer( 0 ), z_renderbuffer( 0 ),
    select_renderbuffer( 0 )
#endif
{
  buildRotationMatrix();
}


void GLWidgetManager::Private::buildRotationMatrix()
{
  rotation = quaternion.inverseRotationMatrix();
}


void GLWidgetManager::Private::setAutoCenter()
{
  center = ( bmino + bmaxo ) / 2.F;
}


void GLWidgetManager::Private::setWindowExtrema()
{
  // determine extrema after transformations

  Transformation	t( 0, 0 );

  t.setQuaternion( quaternion );
  t.invert();
  t.transformBoundingBox( bmino - center, bmaxo - center, bminw, bmaxw );
  bminw[2] -= ( bmaxw[2] - bminw[2] ) * 0.01;
  bmaxw[2] += ( bmaxw[2] - bminw[2] ) * 0.01;
}

// --------


#ifdef ANA_USE_QOPENGLWIDGET
GLWidgetManager::GLWidgetManager( anatomist::AWindow* win, QOpenGLWidget * glw )
#else
GLWidgetManager::GLWidgetManager( anatomist::AWindow* win, QGLWidget * glw )
#endif
  : View( win ), _pd( new GLWidgetManager::Private() )
{
  _pd->glwidget = glw;
  glw->setFocusPolicy( StrongFocus );
  glw->setSizePolicy( QSizePolicy( QSizePolicy::Preferred,
                      QSizePolicy::Preferred ) );
}


GLWidgetManager::~GLWidgetManager()
{
  clearLists();
  clearTexturesAndFBOs();

#ifdef ANA_USE_QOPENGLWIDGET
  if( _pd->z_renderbuffer )
  {
    _pd->glwidget->makeCurrent();
    GLCaps::glDeleteFramebuffers( 1, &_pd->z_framebuffer );
    GLCaps::glDeleteRenderbuffers( 1, &_pd->z_renderbuffer );
    _pd->z_framebuffer = 0;
    _pd->z_renderbuffer = 0;
  }
  if( _pd->select_renderbuffer )
  {
    _pd->glwidget->makeCurrent();
    GLCaps::glDeleteRenderbuffers( 1, &_pd->select_renderbuffer );
    _pd->select_renderbuffer = 0;
  }
#endif

  delete _pd;
}


QObject* GLWidgetManager::qobject()
{
  if( !_pd->qobject )
    _pd->qobject = new GLWidgetManager_Private_QObject( _pd->glwidget, this );
  return _pd->qobject;
}


#ifdef ANA_USE_QOPENGLWIDGET
QOpenGLWidget* GLWidgetManager::qglWidget()
#else
QGLWidget* GLWidgetManager::qglWidget()
#endif
{
  return _pd->glwidget;
}


namespace
{

  void checkDepthPeeling( GLWidgetManager::Private* _pd )
  {
    _pd->depthpeelallowed = true;

    if( GLCaps::numTextureUnits() == 1
        || ( !GLCaps::ext_ARB_shadow() && !GLCaps::ext_SGIX_shadow() ) 
        || ( !GLCaps::ext_SGIX_depth_texture() 
             && !GLCaps::ext_ARB_depth_texture() ) )
      _pd->depthpeelallowed = false;
  }

}


void GLWidgetManager::initializeGL()
{

  // //DEBUG: report the exact GL call that fails
  // glEnable( GL_DEBUG_OUTPUT );
  // glEnable( GL_DEBUG_OUTPUT_SYNCHRONOUS );
  // glDebugMessageCallback( &GLWidgetManager::glDebugCallback, nullptr );

  // depth peeling checks and initialization
  checkDepthPeeling( _pd );
  initTextures();
  initFBOs();
  createFullScreenQuad();

  // "regular" stuff
  glEnable(GL_LIGHTING);
  glDisable(GL_COLOR_MATERIAL);
  glEnable(GL_LIGHT0);
  glMatrixMode(GL_PROJECTION);
  glLoadIdentity();
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
  glEnable(GL_DEPTH_TEST);
  glFrontFace( GL_CW );
  glCullFace( GL_BACK );
  glEnable( GL_CULL_FACE );
  glEnable( GL_NORMALIZE );
  glLightModeli( GL_LIGHT_MODEL_TWO_SIDE, GL_TRUE );

  glClearColor( 1, 1, 1, 1 );

  _pd->backBufferTexture.resize( _pd->glwidget->width()* _pd->glwidget->height() * 3 );
}


void GLWidgetManager::resizeGL( int w, int h )
{
  QWindow *win = qglWidget()->window()->windowHandle();
  if( win )
  {
    w *= win->devicePixelRatio();
    h *= win->devicePixelRatio();
  }
  glViewport( 0, 0, (GLint)w, (GLint)h );
  resizeOtherFramebuffers( w, h );
  resizeTexturesAndFBOs( w, h );
  _pd->resized = true;
}


bool GLWidgetManager::depthPeelingAllowed() const
{
  return _pd->depthpeelallowed;
}


unsigned GLWidgetManager::numTextureUnits() const
{
  return _pd->texunits;
}


bool GLWidgetManager::hasTransparentObjects() const
{
  return _pd->hastransparent;
}


void GLWidgetManager::setTransparentObjects( bool x )
{
  _pd->hastransparent = x;
}


void GLWidgetManager::paintScene()
{
  paintGL();
}

void GLWidgetManager::paintGL()
{
  // cout << "GLWidgetManager::paintGL\n";
#if ANA_USE_QOPENGLWIDGET
  // needed only using offscreen rendering, I don't know why.
  // cout << "invalidating Z buffer.\n";
  _pd->zbufready = false;
#else
  _pd->zbufready = true;
#endif
  if( _pd->zbuftimer )
    _pd->zbuftimer->stop();
  paintGL( Normal );
  _pd->rgbbufready = true;
  if( !_pd->zbufready )
  {
    if( !_pd->zbuftimer )
    {
      _pd->zbuftimer = new QTimer( _pd->glwidget );
      if( !_pd->qobject )
        _pd->qobject = new GLWidgetManager_Private_QObject( _pd->glwidget,
          this );
      _pd->qobject->connect( _pd->zbuftimer, SIGNAL( timeout() ), _pd->qobject,
                             SLOT( updateZBuffer() ) );
    }
    _pd->zbuftimer->setSingleShot( true );
    _pd->zbuftimer->start( 300 );
  }
}


void GLWidgetManager::renderBackBuffer( ViewState::glSelectRenderMode
    selectmode )
{
  _pd->glwidget->makeCurrent();
  DrawMode mode = Normal;
  switch( selectmode )
  {
  case ViewState::glSELECTRENDER_OBJECT:
    mode = ObjectSelect;
    _pd->zbufready = false;
    break;
  case ViewState::glSELECTRENDER_OBJECTS:
    mode = ObjectsSelect;
    _pd->zbufready = false;
    break;
  case ViewState::glSELECTRENDER_POLYGON:
    mode = PolygonSelect;
    _pd->zbufready = false;
    break;
  default:
    break;
  }
  bindOtherFramebuffer( mode );
  setSelectionPass( true );
  paintGL( mode );
  setSelectionPass( false );
  restoreFramebuffer();
}


void GLWidgetManager::updateZBuffer()
{
  stopZBufferTimer();
  if( isZBufferUpToDate() )
    return;
  // cout << "updateZBuffer\n";
  // render the Z buffer without ghost objects
  _pd->glwidget->makeCurrent();
  paintGL( ZSelect );
  setZBufferUpdated( true );
  setRGBBufferUpdated( false );
}


bool GLWidgetManager::isZBufferUpToDate() const
{
  return _pd->zbufready;
}


void GLWidgetManager::setZBufferUpdated( bool x )
{
  _pd->zbufready = x;
}


void GLWidgetManager::stopZBufferTimer()
{
  if( _pd->zbuftimer )
    _pd->zbuftimer->stop();
}

bool GLWidgetManager::isRGBBufferUpToDate() const
{
  return _pd->rgbbufready;
}


void GLWidgetManager::setRGBBufferUpdated( bool x )
{
  _pd->rgbbufready = x;
}


void GLWidgetManager::bindOtherFramebuffer( DrawMode m )
{
#ifdef ANA_USE_QOPENGLWIDGET
  // switch to the adequate framebuffer
  switch( m )
  {
    case ZSelect:
    case ObjectSelect:
    case ObjectsSelect:
    case PolygonSelect:
      if( !_pd->z_framebuffer )
      {
        int w = _pd->glwidget->width();
        int h = _pd->glwidget->height();
        QWindow *win = qglWidget()->window()->windowHandle();
        if( win )
        {
          w *= win->devicePixelRatio();
          h *= win->devicePixelRatio();
        }
        GLCaps::glGenFramebuffers( 1, &_pd->z_framebuffer );
        GLenum status = glGetError();
        if( status != GL_NO_ERROR )
          cerr << "bindOtherFramebuffer 0.9 : OpenGL error: "
            << gluErrorString(status) << endl;
        GLCaps::glBindFramebuffer( GL_FRAMEBUFFER, _pd->z_framebuffer );
        status = glGetError();
        if( status != GL_NO_ERROR )
          cerr << "bindOtherFramebuffer 1.0 : OpenGL error: "
            << gluErrorString(status) << endl;
        GLCaps::glGenRenderbuffers( 1, &_pd->z_renderbuffer );
        GLCaps::glBindRenderbuffer( GL_RENDERBUFFER, _pd->z_renderbuffer );
        GLCaps::glRenderbufferStorage( GL_RENDERBUFFER, GL_DEPTH_COMPONENT24,
                                       w, h );
        GLCaps::glFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                           GL_RENDERBUFFER,
                                           _pd->z_renderbuffer );
        status = glGetError();
        if( status != GL_NO_ERROR )
          cerr << "bindOtherFramebuffer 1.1 : OpenGL error: "
            << gluErrorString(status) << endl;

        GLCaps::glGenRenderbuffers( 1, &_pd->select_renderbuffer );
        GLCaps::glBindRenderbuffer( GL_RENDERBUFFER,
                                    _pd->select_renderbuffer );
        GLCaps::glRenderbufferStorage( GL_RENDERBUFFER, GL_RGBA, w, h );
        GLCaps::glFramebufferRenderbuffer( GL_FRAMEBUFFER,
                                           GL_COLOR_ATTACHMENT0,
                                           GL_RENDERBUFFER,
                                           _pd->select_renderbuffer );
        status = glGetError();
        if( status != GL_NO_ERROR )
          cerr << "bindOtherFramebuffer 2.0 : OpenGL error: "
            << gluErrorString(status) << endl;
      }
      else
        GLCaps::glBindFramebuffer( GL_FRAMEBUFFER, _pd->z_framebuffer );
      break;

    default:
      break;
  }
#endif
}


void GLWidgetManager::resizeOtherFramebuffers( int w, int h )
{
#ifdef ANA_USE_QOPENGLWIDGET
  if( _pd->z_framebuffer )
  {
    GLCaps::glBindFramebuffer( GL_FRAMEBUFFER, _pd->z_framebuffer );
    if( _pd->z_renderbuffer )
    {
      GLCaps::glBindRenderbuffer( GL_RENDERBUFFER, _pd->z_renderbuffer );
      GLCaps::glRenderbufferStorage( GL_RENDERBUFFER, GL_DEPTH_COMPONENT24,
                                    w, h );
    }
    if( _pd->select_renderbuffer )
    {
      GLCaps::glBindRenderbuffer( GL_RENDERBUFFER, _pd->select_renderbuffer );
      GLCaps::glRenderbufferStorage( GL_RENDERBUFFER, GL_RGBA, w, h );
    }
  }
#endif
}


void GLWidgetManager::restoreFramebuffer()
{
#ifdef ANA_USE_QOPENGLWIDGET
  GLCaps::glBindFramebuffer( GL_FRAMEBUFFER,
                             _pd->glwidget->defaultFramebufferObject() );
#endif
}


void GLWidgetManager::paintGL( DrawMode m, int virtualWidth,
                               int virtualHeight )
{
  // cout << "paintGL mode " << m << ", " << virtualWidth << ", " << virtualHeight << ", useDepthPeeling: " << _pd->useDepthPeeling << endl;
  int width = _pd->glwidget->width(), height = _pd->glwidget->height();
  if( virtualWidth != 0 )
    width = virtualWidth;
  if( virtualHeight != 0 )
    height = virtualHeight;

  _pd->cameraChanged = false;

  bindOtherFramebuffer( m );

  glMatrixMode( GL_MODELVIEW );
  glPushMatrix();
  glMatrixMode( GL_PROJECTION );
  glPushMatrix();

  glPushAttrib( GL_ENABLE_BIT | GL_POLYGON_BIT | GL_LIGHTING_BIT );
  glEnable(GL_LIGHTING);
  glDisable(GL_COLOR_MATERIAL);
  glEnable(GL_LIGHT0);
  glEnable(GL_DEPTH_TEST);
  glFrontFace( GL_CW );
  glCullFace( GL_BACK );
  glEnable( GL_CULL_FACE );
  glEnable( GL_NORMALIZE );
  glLightModeli( GL_LIGHT_MODEL_TWO_SIDE, GL_TRUE );
  glClearColor( 1, 1, 1, 1 );

  project( width, height );

  if( m != ObjectSelect && m != ObjectsSelect && m != PolygonSelect )
  {
    // Lighting is described in the viewport coordinate system
    if( glIsList( _pd->light ) )
      glCallList( _pd->light );
  }

  // Clear the viewport
  glClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );

  // Modelview matrix: we only apply rotation for now!
  //glTranslatef( _pd->campos[0], _pd->campos[1], _pd->campos[2] );
  glLoadMatrixf( &_pd->rotation[0] );

  /*  if (_compassOn)
    {
      // Projection matrix: save before redefining locally for compass
      glMatrixMode(GL_PROJECTION);
      glPushMatrix();

      // Viewport to draw compass into
      compassWinDim = (_dimx/4 < 70) ? _dimx/4 : 70;
      glViewport(0, 0, compassWinDim, compassWinDim);

      // Projection matrix: compass needs this orthographic projection
      glMatrixMode(GL_PROJECTION);
      glLoadIdentity();
      orthoMinX = - 1.0;
      orthoMinY = - 1.0;
      orthoMinZ = - 1.0;
      orthoMaxX =   1.0;
      orthoMaxY =   1.0;
      orthoMaxZ =   1.0;
      glOrtho(orthoMinX, orthoMaxX, 
	      orthoMinY, orthoMaxY, 
	      orthoMinZ, orthoMaxZ);

      // Draw compass
      glClear(GL_DEPTH_BUFFER_BIT);
      glCallList(_3DGuide->GetCompassGLList());

      // Projection matrix: restore
      glMatrixMode(GL_PROJECTION);
      glPopMatrix();
      }*/

  // Viewport to draw objects into
  QWindow *win = qglWidget()->window()->windowHandle();
  if( win )
  {
    width *= win->devicePixelRatio();
    height *= win->devicePixelRatio();
  }
  glViewport( 0, 0, width, height );

  // Modelview matrix: we can now apply translation and left-right mirroring
  glMatrixMode( GL_MODELVIEW );
  glScalef( _pd->invertX ? -1 : 1, _pd->invertY ? -1 : 1, _pd->invertZ ? -1 : 1 );
  glTranslatef( -_pd->center[0], -_pd->center[1], -_pd->center[2] );

  // Draw frame
  /*if (_frameOn)
    glCallList(_3DGuide->GetFrameGLList());*/

  anatomist::GLPrimitives drawPrimitives;
  
  if(!_pd->isOutlinedRendering)
  {
    drawPrimitives = _permanentprimitives;
    drawPrimitives.insert( drawPrimitives.end(), _tempprimitives.begin(), _tempprimitives.end() );
    drawObjects( m, &drawPrimitives );
  }
  else
  {
    drawPrimitives.insert(drawPrimitives.end(), _permanentprimitives.begin(), next(_permanentprimitives.begin(), _permanentprimitives.size() / 2));
    drawPrimitives.insert( drawPrimitives.end(), _tempprimitives.begin(), _tempprimitives.end() );
    setUniformOutlinedRendering(false);
    drawObjects( m, &drawPrimitives );

    drawPrimitives.clear();

    auto secondHalf = std::next(_permanentprimitives.begin(), _permanentprimitives.size() / 2)++;
    drawPrimitives.insert(drawPrimitives.end(), secondHalf, _permanentprimitives.end());
    setUniformOutlinedRendering(true);
    drawObjects( m, &drawPrimitives );

    setUniformOutlinedRendering(false);
  }


  glPopAttrib();
  glMatrixMode( GL_PROJECTION );
  glPopMatrix();
  glMatrixMode( GL_MODELVIEW );
  glPopMatrix();
}


void GLWidgetManager::drawObjects( DrawMode m, GLPrimitives* pl)
{
  GLenum err;
  while(glGetError() != GL_NO_ERROR)
  {
    // Clear previous errors
  }

  // Draw objects
  // cout << "GLWidgetManager::drawObjects " << m << endl;

  GLPrimitives::const_iterator	il = pl->begin(),
      el = pl->end();

  if( _pd->isSelectionPass )
  {
    il = _selectprimitives.begin();
    el = _selectprimitives.end();
  }

  if(_pd->useDepthPeeling && !_pd->isSelectionPass && m == Normal)
  {
    // the context is already current here; makeCurrent() would rebind the
    // widget's default framebuffer and lose the actual target (snapshots...)
    GLint target = 0;
    glGetIntegerv( GL_DRAW_FRAMEBUFFER_BINDING, &target );
    _pd->peelTargetFbo = target;

    // offscreen renderings (snapshots) use their own viewport: keep it for
    // the blend pass
    glGetIntegerv( GL_VIEWPORT, _pd->peelViewport );
    

    GLenum err;

    while( glGetError() != GL_NO_ERROR ){}

    depthPeeling(pl);
    err = glGetError();
    if( err != GL_NO_ERROR )
      cerr << "GLWidgetManager::drawObjects: OpenGL error after depthPeeling: "
          << gluErrorString( err ) << endl;


    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
   
    blendPass();
    err = glGetError();
    if( err != GL_NO_ERROR )
      cerr << "GLWidgetManager::drawObjects: OpenGL error after blendPass: "
            << gluErrorString( err ) << endl;
    
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
  }
  else
  {
    for( ; il!=el; ++il )
    {
      if( (*il)->ghost() )
        switch( m )
        {
        case Normal:
          _pd->zbufready = false;
          (*il)->callList();
          break;
        case ZSelect:
          break;
        default:
          break;
        }
      else
      {
        GLenum err;
        while( glGetError() != GL_NO_ERROR )
        {
          // Clear previous errors
        }
        err = glGetError();
        if( err != GL_NO_ERROR )
        {
          cerr << "GLWidgetManager::drawObjects: OpenGL error before callList: "
                << gluErrorString( err ) << endl;
        }
        (*il)->callList();
        err = glGetError();
      }
        
    }
  }
}

void GLWidgetManager::initTextures()
{
  int w, h;
  deviceSize( w, h );

  _pd->colorTextures.clear();
  _pd->depthTextures.clear();
  _pd->keyTextures.clear();
  for( int i = 0; i < _pd->nbLayers; ++i )
  {
    _pd->depthTextures.push_back( makeLayerTexture( w, h, QOpenGLTexture::D32F ) );
    _pd->colorTextures.push_back( makeLayerTexture( w, h, QOpenGLTexture::RGBA32F ) );
    _pd->keyTextures.push_back( makeLayerTexture( w, h, QOpenGLTexture::RG32U ) );
  }
}

void GLWidgetManager::resizeTexturesAndFBOs( int w, int h )
{
  if( _pd->fbos.size() != size_t( _pd->nbLayers ) )
    return;
  qglWidget()->makeCurrent();
  for( int i = 0; i < _pd->nbLayers; ++i )
  {
    delete _pd->colorTextures[i];
    delete _pd->depthTextures[i];
    delete _pd->keyTextures[i];
    _pd->colorTextures[i] = makeLayerTexture( w, h, QOpenGLTexture::RGBA32F );
    _pd->depthTextures[i] = makeLayerTexture( w, h, QOpenGLTexture::D32F );
    _pd->keyTextures[i] = makeLayerTexture( w, h, QOpenGLTexture::RG32U );
    attachLayer( _pd->fbos[i], _pd->colorTextures[i], _pd->keyTextures[i],
                 _pd->depthTextures[i] );
    _pd->fbos[i]->release();
  }
}

void GLWidgetManager::initFBOs()
{
  int w, h;
  deviceSize( w, h );

  _pd->fbos.clear();
  _pd->fbos.reserve( _pd->nbLayers );
  QOpenGLFramebufferObjectFormat format;
  format.setAttachment( QOpenGLFramebufferObject::NoAttachment );
  for( int i = 0; i < _pd->nbLayers; ++i )
  {
    QOpenGLFramebufferObject* fbo = new QOpenGLFramebufferObject( w, h, format );
    if( !fbo->isValid() )
    {
      std::cerr << "Failed to create framebuffer object" << std::endl;
      delete fbo;
      return;
    }
    attachLayer( fbo, _pd->colorTextures[i], _pd->keyTextures[i],
                 _pd->depthTextures[i] );
    if( glCheckFramebufferStatus( GL_FRAMEBUFFER ) != GL_FRAMEBUFFER_COMPLETE )
    {
      std::cerr << "Framebuffer is not complete" << std::endl;
      fbo->release();
      delete fbo;
      return;
    }
    fbo->release();
    _pd->fbos.push_back( fbo );
  }
}

void GLWidgetManager::clearTexturesAndFBOs()
{
  qglWidget()->makeCurrent();
  qDeleteAll( _pd->colorTextures );
  _pd->colorTextures.clear();
  qDeleteAll( _pd->depthTextures );
  _pd->depthTextures.clear();
  qDeleteAll( _pd->keyTextures );
  _pd->keyTextures.clear();
  qDeleteAll( _pd->fbos );
  _pd->fbos.clear();
  if( _pd->fullScreenQuadList != 0 )
  {
    glDeleteLists( _pd->fullScreenQuadList, 1 );
    _pd->fullScreenQuadList = 0;
  }
}

void GLWidgetManager::createFullScreenQuad()
{
  if( _pd->fullScreenQuadList == 0 )
  {
    _pd->fullScreenQuadList = glGenLists( 1 );
    glNewList( _pd->fullScreenQuadList, GL_COMPILE );

    glBegin( GL_TRIANGLES );
    glTexCoord2f(0.0f, 0.0f);
    glVertex2f(-1.0f, -1.0f);
    glTexCoord2f(1.0f, 0.0f);
    glVertex2f(1.0f, -1.0f);
    glTexCoord2f(1.0f, 1.0f);
    glVertex2f(1.0f, 1.0f);

    glTexCoord2f(0.0f, 0.0f);
    glVertex2f(-1.0f, -1.0f);
    glTexCoord2f(1.0f, 1.0f);
    glVertex2f(1.0f, 1.0f);
    glTexCoord2f(0.0f, 1.0f);
    glVertex2f(-1.0f, 1.0f);

    glEnd();
    glEndList();
  }
}

void GLWidgetManager::drawFullScreenQuad()
{
  if( _pd->fullScreenQuadList != 0 )
  {
    glCallList(_pd->fullScreenQuadList);
  }
}

void GLWidgetManager::blendPass()
{

  carto::rc_ptr<QOpenGLShaderProgram> prog = ShaderProgramCache::instance().blendProgram();

  GLenum err;
  while(glGetError() != GL_NO_ERROR){}

  glBindFramebuffer(GL_FRAMEBUFFER, _pd->peelTargetFbo);
  glBindFramebuffer( GL_FRAMEBUFFER, _pd->peelTargetFbo );
  glViewport( _pd->peelViewport[0], _pd->peelViewport[1],
              _pd->peelViewport[2], _pd->peelViewport[3] );

  glEnable(GL_BLEND);
  glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

  GLint maxUnits = 0;
  glGetIntegerv( GL_MAX_TEXTURE_IMAGE_UNITS, &maxUnits );
  int nbLayers = std::min( { _pd->nbLayers, (int) _pd->colorTextures.size(), (int) maxUnits, 16 } );

  prog->bind();
  int nBound = 0;
  for( int i = 0; i < nbLayers; ++i )
  {
    QOpenGLTexture *tex = _pd->colorTextures[i];
    if( !tex || !tex->isCreated() )
    {
      cerr << "blendPass: color texture " << i << " is invalid" << endl;
      break;
    }
    glActiveTexture( GL_TEXTURE0 + i );
    tex->bind();
    std::string uniformName = "u_layerTexture[" + std::to_string( i ) + "]";
    prog->setUniformValue( uniformName.c_str(), i );
    ++nBound;
  }
  prog->setUniformValue( "u_numLayers", nBound );

  drawFullScreenQuad();

  prog->release();
  for( int i = 0; i < nBound; ++i )
    _pd->colorTextures[i]->release( GLuint( i ) );
  glActiveTexture( GL_TEXTURE0 );
  glDisable( GL_BLEND );
}

void GLWidgetManager::depthPeeling( GLPrimitives* pl )
{
  const GLfloat clearColor[4] = { 0.f, 0.f, 0.f, 0.f };
  const GLuint clearKey[4] = { 0, 0, 0, 0 };
  const GLfloat clearDepth = 1.f;
  const int depthUnit = _pd->depthPeelingUnitTexture;
  const int keyUnit = depthPeelingKeyUnitTexture();


   for( int i = 0; i < _pd->nbLayers; ++i )
  {
    _pd->fbos[i]->bind();
    const GLenum buffers[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
    glDrawBuffers( 2, buffers );

    // the objects display lists replayed below may change these states:
    // re-assert them for every layer (depth mask / color mask also gate
    // glClearBuffer*)
    glEnable( GL_DEPTH_TEST );
    glDepthFunc( GL_LESS );
    glDepthMask( GL_TRUE );
    glColorMask( GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE );
    glDisable( GL_BLEND );

    glClearBufferfv( GL_COLOR, 0, clearColor );
    glClearBufferuiv( GL_COLOR, 1, clearKey );
    glClearBufferfv( GL_DEPTH, 0, &clearDepth );
    if( i > 0 )
    {
      _pd->depthTextures[i-1]->bind( depthUnit );
      _pd->keyTextures[i-1]->bind( keyUnit );
    }
    _pd->currentLayer = i;

    for( auto & primitive : *pl )
      primitive->callList();


    _pd->fbos[i]->release();
    if( i > 0 )
    {
      _pd->depthTextures[i-1]->release( depthUnit );
      _pd->keyTextures[i-1]->release( keyUnit );
    }
  }
  glActiveTexture( GL_TEXTURE0 );
  glBindFramebuffer( GL_FRAMEBUFFER, _pd->peelTargetFbo );
  _pd->currentLayer = 0;
}



void GLWidgetManager::clearLists()
{
  _selectprimitives.clear();
}


GLPrimitives GLWidgetManager::permanentPrimitives() const
{
  return( _permanentprimitives );
}

GLPrimitives GLWidgetManager::tempPrimitives() const
{
  return( _tempprimitives );
}

GLPrimitives& GLWidgetManager::permanentPrimitivesRef()
{
  return( _permanentprimitives );
}

GLPrimitives& GLWidgetManager::tempPrimitivesRef()
{
  return( _tempprimitives );
}


void GLWidgetManager::setSelectionPrimitives( const GLPrimitives & pl )
{
  _selectprimitives = pl;
}


GLPrimitives GLWidgetManager::selectionPrimitives() const
{
  return( _selectprimitives );
}

GLPrimitives& GLWidgetManager::selectionPrimitivesRef()
{
  return( _selectprimitives );
}

void GLWidgetManager::setSelectionPass( bool x )
{
  _pd->isSelectionPass = x; 
}

bool GLWidgetManager::isSelectionPass() const
{
  return _pd->isSelectionPass;
}

void GLWidgetManager::setFlatShading( bool x )
{
  _pd->isFlatShading = x;
}

bool GLWidgetManager::isFlatShading() const
{
  return _pd->isFlatShading;
}

bool GLWidgetManager::isOutlinedRendering() const
{
  return _pd->uniformOutlinedRendering;
}

void GLWidgetManager::setOutlinedRendering( bool x )
{
  _pd->isOutlinedRendering = x;
}

void GLWidgetManager::setUniformOutlinedRendering( bool x )
{
  _pd->uniformOutlinedRendering = x;
}

void GLWidgetManager::setExtrema( const Point3df & bmin,
                                  const Point3df & bmax )
{
  // cout << "GLWidgetManager::setExtrema: " << bmin << ", " << bmax << endl;
  _pd->bmino = bmin;
  _pd->bmaxo = bmax;

  if( _pd->autocenter )
    _pd->setAutoCenter();

  _pd->setWindowExtrema();
}


void GLWidgetManager::setWindowExtrema( const Point3df & bmin,
                                        const Point3df & bmax )
{
  // cout << "GLWidgetManager::setWindowExtrema: " << bmin << ", " << bmax << endl;
  if( _pd->lefteye )
  {
    _pd->bminw = bmin + _pd->lefteye->windowBoundingMin() - _pd->bminw;
    _pd->bmaxw = bmax + _pd->lefteye->windowBoundingMax() - _pd->bmaxw;
  }
  else
  {
    _pd->bminw = bmin;
    _pd->bmaxw = bmax;
  }
}


Point3df GLWidgetManager::boundingMin() const
{
  return( _pd->bmino );
}


Point3df GLWidgetManager::boundingMax() const
{
  return( _pd->bmaxo );
}


Point3df GLWidgetManager::windowBoundingMin() const
{
  return( _pd->bminw );
}


Point3df GLWidgetManager::windowBoundingMax() const
{
  return( _pd->bmaxw );
}


void GLWidgetManager::setLightGLList( GLuint l )
{
  _pd->light = l;
}


GLuint GLWidgetManager::lightGLList() const
{
  return _pd->light;
}


QSize GLWidgetManager::sizeHint() const
{
  return( _pd->prefSize );
}


void GLWidgetManager::record()
{
  if( _pd->saveInProgress )
    return;
  // flush buffered events, without saving pictures
  _pd->saveInProgress = true;
  // aWindow()->show();
  qApp->processEvents();
  _pd->saveInProgress = false;

  QString	num = QString::number( _pd->recIndex );
  while( num.length() < 4 )
    num.insert( 0, '0' );
  QString	filename = _pd->recordBaseName + num + _pd->recordSuffix;

  cout << "writing " << filename.toStdString() << endl;
  saveContents( filename, _pd->recordFormat, _pd->recordWidth,
                _pd->recordHeight );
  ++_pd->recIndex;
}


void GLWidgetManager::saveContents( const QString & filename,
                                    const QString & format,
                                    int width, int height )
{
  if( _pd->saveInProgress )
    return;
  _pd->saveInProgress = true;

  QString	f;
  if( format.isNull() )
    {
      f = stringUpper( FileUtil::extension( filename.toStdString() ) ).c_str();
      if( f == "JPG" )
        f = "JPEG";
    }
  else
    f = format;

  if( _pd->otherbuffers )
  {
    unsigned	i;
    int	mode;
    for( i=0; i<31; ++i )
    {
      mode = _pd->otherbuffers & (1<<i);
      if( mode )
        saveOtherBuffer( filename, f, mode, width, height );
    }
  }
  _pd->saveInProgress = false;
}


void GLWidgetManager::saveOtherBuffer( const QString & filename,
                                       const QString & format, int bufmode,
                                       int width, int height )
{
  QImage pix = snapshotImage( bufmode, width, height );
  QString	ext;

  switch( bufmode )
  {
  case 2:	// alpha buffer
    ext = "-alpha";
    break;
  case 4:	// RGBA
    ext = "-rgba";
    break;
  case 8:	// depth
    ext = "-depth";
    break;
  case 16:	// luminance
    ext = "-luminance";
    break;
  default:	// RGB buffer
    break;
  }

  QString	alphaname = filename;
  int pos = alphaname.lastIndexOf( '.' );
  if( pos == -1 )
    pos = alphaname.length();
  alphaname = alphaname.insert( pos, ext );
//   cout << "saving " << alphaname.toStdString() << endl;
  pix.save( alphaname, format.toStdString().c_str(), 100 );
}


QImage GLWidgetManager::snapshotImage( int bufmode, int width, int height )
{
  bool use_framebuffer = GLCaps::hasFramebuffer();

  int wwidth = _pd->glwidget->width();
  int wheight = _pd->glwidget->height();

  if( !use_framebuffer &&
      ( ( width != 0 && width != wwidth )
        || (height != 0 && height != wheight ) ) )
  {
    cout << "Warning: Framebuffer rendering is unavailable. "
      << "Using on-screen snapshot.\n";
    use_framebuffer = false;
  }

  if( width == 0 || !use_framebuffer )
    width = wwidth;
  if( height == 0 || !use_framebuffer )
    height = wheight;

  QWidget *awindow = dynamic_cast<QWidget *>( aWindow() );
  if( !awindow )
  {
    cerr << "Problem in GLWidgetManager::saveOtherBuffer: window is not "
      << "a QWidget !\n";
    return QImage();
  }

  bool setdontshow = false;
  if( !awindow->isVisible()
      && !awindow->testAttribute( Qt::WA_DontShowOnScreen ) )
  {
    /* The OpenGL context is bound to the on-screen window. Even if rendering
       to a framebuffer, if the window is hidden, nothing will be rendered.
       A solution is to use the WA_DontShowOnScreen flag, then show() the
       window. It seems to work that way (and nothing is actually displayed
       on screen).
     */
    setdontshow = true;
    awindow->setAttribute( Qt::WA_DontShowOnScreen );
  }

  awindow->show();
  awindow->ensurePolished();
  // processing events just once is not always enough.
  // maybe some events send additional ones (timers in AWindow3D)
  qApp->sendPostedEvents();
  qApp->processEvents();
  qApp->processEvents();

  _pd->glwidget->makeCurrent();

  // CHANGED: initialized, fb is tested / rebound later even when unused
  GLuint fb = 0, depth_rb = 0, color_tex = 0;
  GLint devwidth = width;
  GLint devheight = height;
  QWindow *win = qglWidget()->window()->windowHandle();
  if( win )
  {
    // width and height are in device dims, and are used as virtual dims
    width /= win->devicePixelRatio();
    height /= win->devicePixelRatio();
  }
  GLenum status;

  /* NEW: depth peeling layers must match the offscreen size (custom-size
     snapshots / recordings). Done before binding the snapshot framebuffer,
     since resizing rebinds the widget's one. Restored at the end. */
  bool resizedLayers = false;
  if( use_framebuffer && _pd->useDepthPeeling )
  {
    int ww, wh;
    deviceSize( ww, wh );
    if( devwidth != ww || devheight != wh )
    {
      resizeTexturesAndFBOs( devwidth, devheight );
      resizedLayers = true;
    }
  }

  if( use_framebuffer )
  {
    glGenTextures( 1, &color_tex );
    status = glGetError();
    if( status != GL_NO_ERROR )
      cerr << "snap 1 : OpenGL error: " << gluErrorString(status) << endl;
    glBindTexture( GL_TEXTURE_2D, color_tex );
    glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT );
    glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT );
    glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
    glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
    //NULL means reserve texture memory, but texels are undefined
    glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, devwidth, devheight, 0, GL_BGRA,
                  GL_UNSIGNED_BYTE, NULL );

    GLCaps::glGenFramebuffers( 1, &fb );
    GLCaps::glBindFramebuffer( GL_FRAMEBUFFER, fb );
    status = glGetError();
    if( status != GL_NO_ERROR )
      cerr << "snap 1.1 : OpenGL error: " << gluErrorString(status) << endl;
    GLCaps::glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                    GL_TEXTURE_2D, color_tex, 0 );
    GLCaps::glGenRenderbuffers( 1, &depth_rb );
    GLCaps::glBindRenderbuffer( GL_RENDERBUFFER, depth_rb );
    GLCaps::glRenderbufferStorage( GL_RENDERBUFFER, GL_DEPTH_COMPONENT24,
                                   devwidth, devheight );
    GLCaps::glFramebufferRenderbuffer( GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                       GL_RENDERBUFFER, depth_rb );

    GLenum status;
    status = GLCaps::glCheckFramebufferStatus( GL_FRAMEBUFFER );
    bool fb_ok = false;
    switch(status)
    {
    case GL_FRAMEBUFFER_COMPLETE:
      fb_ok = true;
      break;
    case GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT:
      cout << "GL_FRAMEBUFFER_INCOMPLETE_ATTACHMENT\n";
      break;
    case GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS_EXT:
      cout << "GL_FRAMEBUFFER_INCOMPLETE_DIMENSIONS\n";
      break;
    case GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT:
      cout << "GL_FRAMEBUFFER_INCOMPLETE_MISSING_ATTACHMENT\n";
      break;
    case GL_FRAMEBUFFER_UNSUPPORTED:
      cout << "GL_FRAMEBUFFER_UNSUPPORTED\n";
      break;
    default:
      cout << "Framebuffer is not working for a unknown reason.\n";
    }
    if( fb_ok )
    {
      // setupView();
      paintGL( Normal, width, height );
      status = glGetError();
      if( status != GL_NO_ERROR )
        cerr << "snap 2 : OpenGL error: " << gluErrorString(status) << endl;
      _pd->rgbbufready = true;
    }
    else
    {
      cout << "Warning: Framebuffer rendering is not working. "
        << "Using on-screen snapshot.\n";
      // problem with FB: release resources and switch to on-screen mode
      GLuint old_fb = 0;
#ifdef ANA_USE_QOPENGLWIDGET
      if( dynamic_cast<QOpenGLWidget *>( this ) )
        old_fb = dynamic_cast<QOpenGLWidget *>( this )
          ->defaultFramebufferObject();
#endif
      GLCaps::glBindFramebuffer( GL_FRAMEBUFFER, old_fb );
      glDeleteTextures( 1, &color_tex );
      GLCaps::glDeleteRenderbuffers( 1, &depth_rb );
      GLCaps::glDeleteFramebuffers( 1, &fb );
      use_framebuffer = false;
      width = wwidth;
      height = wheight;
      // CHANGED: the on-screen fallback renders at the widget size
      devwidth = wwidth;
      devheight = wheight;
      if( win )
      {
        devwidth *= win->devicePixelRatio();
        devheight *= win->devicePixelRatio();
      }
    }
  }
  if( !use_framebuffer )
  {
    // without framebuffer
    //setupView();
    if( !_pd->rgbbufready )
    {
      paintGL( Normal );
      _pd->rgbbufready = true;
    }
  }

  int		depth;
  GLenum	mode;
  bool		alpha;
  QImage::Format iformat;
  QImage        pix;

  // CHANGED: fb may have been deleted (fallback to on-screen rendering)
  GLuint readFb
    = use_framebuffer ? fb : _pd->glwidget->defaultFramebufferObject();
  GLCaps::glBindFramebuffer( GL_FRAMEBUFFER, readFb );
  glPixelStorei( GL_PACK_ALIGNMENT, 4 ); // QImage buffers seem to align to 4
  glPixelStorei( GL_PACK_SKIP_PIXELS, 0 );
  status = glGetError();
  if( status != GL_NO_ERROR )
    cerr << "snap 3 : OpenGL error: " << gluErrorString(status) << endl;
  // CHANGED: GL_FRONT / GL_BACK are invalid while a FBO is bound
  glReadBuffer( use_framebuffer ? GL_COLOR_ATTACHMENT0 : GL_BACK );

  switch( bufmode )
  {
    case 2:	// alpha buffer
      depth = 8;
      mode = GL_ALPHA;
      alpha = false;
      iformat = QImage::Format_Indexed8;
      break;
    case 4:	// RGBA
      depth = 32;
      mode = GL_BGRA;
      alpha = true;
      iformat = QImage::Format_ARGB32;
      break;
    case 8:	// depth
      depth = 8;
      mode = GL_DEPTH_COMPONENT;
      alpha = false;
      iformat = QImage::Format_Indexed8;
      break;
    case 16:	// luminance
      depth = 8;
      mode = GL_LUMINANCE;
      alpha = false;
      iformat = QImage::Format_Indexed8;
      break;
    default:	// RGB buffer
      depth = 32;
      mode = GL_BGRA;
      alpha = false;
      iformat = QImage::Format_RGB32;
      break;
  }

  if( pix.isNull() )
  {
    int	ncol = 0;
    if( depth == 8 )
      ncol = 256;
    pix = QImage( devwidth, devheight, iformat );
    int	i;
    for( i=0; i<ncol; ++i )
      pix.setColor( i, qRgb(i,i,i) );
    // read the GL buffer
    glReadPixels( 0, 0, devwidth, devheight,
                  mode, GL_UNSIGNED_BYTE, pix.bits() );

    pix = pix.mirrored( false, true );
    if( depth == 32 && QSysInfo::ByteOrder != QSysInfo::LittleEndian )
    {
      cout << "change bit order\n";
      // CHANGED: device pixels, the size of pix
      int n = devwidth * devheight;
      unsigned char *buf = pix.bits(), c;
      for( i=0; i<n; ++i )
      {
        c = *buf;
        *buf = *(buf+3);
        ++buf;
        *(buf+2) = c;
        c = *buf;
        *buf = *(buf+1);
        ++buf;
        *buf = c;
        ++buf;
        ++buf;
      }
    }

    if( alpha && _pd->transparentBackground && bufmode == 4
        && _pd->backgroundAlpha != 255 && depth == 32 )
    {
      // CHANGED: device pixels, this is what glReadPixels returns
      int n = devwidth * devheight, y, w = devwidth;
      vector<GLfloat> buffer( n, 2. );
      // NEW: the depth peeling blend pass writes no depth: use the nearest
      // layer's depth instead
      bool peelDepth = _pd->useDepthPeeling && !_pd->fbos.empty();
      if( peelDepth )
        GLCaps::glBindFramebuffer( GL_READ_FRAMEBUFFER,
                                   _pd->fbos[0]->handle() );
      // read Z buffer
      glReadPixels( 0, 0, devwidth, devheight,
                    GL_DEPTH_COMPONENT, GL_FLOAT, &buffer[0] );
      if( peelDepth )
        GLCaps::glBindFramebuffer( GL_READ_FRAMEBUFFER, readFb );
      unsigned char *buf = pix.bits();
      // TODO: WHY THIS y-inversion ???
      for( y=devheight-1; y>=0; --y )
        for( i=0; i<w; ++i )
        {
          buf += 3;
          if( buffer[i+y*w] >= 1. )
            *buf = _pd->backgroundAlpha;
          ++buf;
        }
    }
  }

  if( setdontshow )
  {
    awindow->hide();
    awindow->setAttribute( Qt::WA_DontShowOnScreen, false );
  }

  if( use_framebuffer )
  {
    // Bind back the default framebuffer, which means render to back buffer,
    // as a result, fb is unbound
    GLuint old_fb = 0;
#ifdef ANA_USE_QOPENGLWIDGET
    if( dynamic_cast<QOpenGLWidget *>( this ) )
      old_fb = dynamic_cast<QOpenGLWidget *>( this )
        ->defaultFramebufferObject();
#endif
    GLCaps::glBindFramebuffer( GL_FRAMEBUFFER, old_fb );
    glDeleteTextures( 1, &color_tex );
    GLCaps::glDeleteRenderbuffers( 1, &depth_rb );
    GLCaps::glDeleteFramebuffers( 1, &fb );
  }

  // NEW: back to the widget size for on-screen rendering
  if( resizedLayers )
  {
    int ww, wh;
    deviceSize( ww, wh );
    resizeTexturesAndFBOs( ww, wh );
  }

  return pix;
}


void GLWidgetManager::setBackgroundAlpha( float a )
{
  _pd->backgroundAlpha = uint8_t( a * 255.9 );
}


void GLWidgetManager::updateGL()
{
  if( _pd->glwidget
    && dynamic_cast<QGraphicsView *>( _pd->glwidget->parent() ) )
  {
    // cout << "updateGL in a QGraphicsView\n";
    QGraphicsView *gv
      = dynamic_cast<QGraphicsView *>( _pd->glwidget->parent() );
    if( gv->scene() )
      gv->scene()->update();
  }
  else if( _pd->glwidget )
  {
#ifdef ANA_USE_QOPENGLWIDGET
    if( dynamic_cast<QOpenGLWidget *>( this ) == _pd->glwidget )
      _pd->glwidget->QOpenGLWidget::update();
    else
      _pd->glwidget->update();
#else
    if( dynamic_cast<QGLWidget *>( this ) == _pd->glwidget )
      _pd->glwidget->QGLWidget::updateGL();
    else
      _pd->glwidget->updateGL();
#endif
  }

  if( _pd->record )
    record();
  if( _pd->righteye )
    _pd->righteye->updateGL();
}


namespace
{

  QString formatFromName( const QString & name )
  {
    int x = name.lastIndexOf( '.' );
    if( x < 0 )
      return QString();
    QString suf = name.right( name.length() - x );
    if( suf == ".jpg" || suf == ".JPG" )
      return "JPEG";
    else if( suf == ".png" || suf == ".png" )
      return "PNG";
    else if( suf == ".bmp" || suf == ".BMP" )
      return "BMP";
    else if( suf == ".pbm" || suf == ".PBM" )
      return "PBM";
    else if( suf == ".ppm" || suf == ".PPM" )
      return "PPM";
    else if( suf == ".pgm" || suf == ".PGM" )
      return "PGM";
    else if( suf == ".xpm" || suf == ".XPM" )
      return "XPM";
    else
      return "PNG";
    return QString();
  }


QStringList fileAndFormat( const QString & caption )
{
  QStringList	res;

  QList<QByteArray>	formats = QImageWriter::supportedImageFormats();
  QList<QByteArray>::iterator	fi, fe = formats.end();
  QStringList		filter;
  char		*c;
  bool		def = false;
  unsigned	i = 0;
  list<unsigned>	flist;
  QString genformat = "All image formats (";

  for( fi=formats.begin(); fi!=fe; ++fi, ++i )
  {
    c = fi->data();
    c = (char *)stringUpper(c).c_str();
    if( !strcmp( c, "JPEG" ) )
    {
      filter.prepend( "JPEG (*.jpg)" );
      flist.push_front( i );
      def = true;
      genformat += " *.jpg";
    }
    else if( !strcmp( c, "PNG" ) )
    {
      if( !def )
      {
        filter.prepend( "PNG (*.png)" );
        def = true;
        flist.push_front( i );
      }
      else
      {
        filter.append( "PNG (*.png)" );
        flist.push_back( i );
      }
      genformat += " *.png";
    }
    else if( !strcmp( c, "BMP" ) )
    {
      if( !def )
      {
        filter.prepend( "BMP (*.bmp)" );
        def = true;
        flist.push_front( i );
      }
      else
      {
        filter.append( "BMP (*.bmp)" );
        flist.push_back( i );
      }
      genformat += " *.bmp";
    }
    else if( !strcmp( c, "PBM" ) )
    {
      filter.append( "PBM (*.pbm)" );
      flist.push_back( i );
      genformat += " *.pbm";
    }
    else if( !strcmp( c, "PPM" ) )
    {
      filter.append( "PPM (*.ppm)" );
      flist.push_back( i );
      genformat += " *.ppm";
    }
    else if( !strcmp( c, "PGM" ) )
    {
      filter.append( "PGM (*.pgm)" );
      flist.push_back( i );
      genformat += " *.pgm";
    }
    else if( !strcmp( c, "XPM" ) )
    {
      filter.append( "XPM (*.xpm)" );
      flist.push_back( i );
      genformat += " *.xpm";
    }
    else if( !strcmp( c, "XBM" ) )
    {
      filter.append( "XBM (*.xbm)" );
      flist.push_back( i );
      genformat += " *.xbm";
    }
    else
    {
      filter.append( c );
      flist.push_back( i );
    }
  }
  filter.prepend( genformat + " )" );

  QFileDialog	& fdiag = fileDialog();
  fdiag.setNameFilter( filter.join( ";;" ) );
  fdiag.setWindowTitle( caption );
  fdiag.setFileMode( QFileDialog::AnyFile );
  fdiag.setAcceptMode( QFileDialog::AcceptSave );
  if( fdiag.exec() )
  {
    QStringList	filenames = fdiag.selectedFiles();
    if( !filenames.isEmpty() )
    {
      QString filename = filenames[0];
      QString format = fdiag.selectedNameFilter();
      QString format2 = formatFromName( filename );
      if( format2.isEmpty() )
      {
        int				nf = filter.indexOf( format );
        list<unsigned>::iterator	il;

        if( nf > 0 && nf <= (int) formats.count() )
          {
            --nf; // skip the generic one
            for( i=0, il=flist.begin(); i<(unsigned)nf; ++i, ++il ) {}
            format = formats.at( *il );
          }
        else
          format = "JPEG";
      }
      else
        format = format2;
      res.append( filename );
      res.append( format );
      //cout << "format : " << format << endl;
    }
  }

  return( res );
}

} // namespace {}


void GLWidgetManager::saveContents()
{
  QStringList	names = fileAndFormat( "Save window image" );
  if( names.count() != 2 )
    {
      cout << "save aborted\n";
      return;
    }

  saveContents( names.first(), names.last() );
}


namespace
{

  bool askSize( int & width, int & height, QWidget* parent )
  {
    QDialog rv( parent );
    rv.setObjectName( "snapshot_size" );
    rv.setModal( true );
    rv.setWindowTitle( QObject::tr( "Snapshot size", "AWindow3D" ) );
    QVBoxLayout *l = new QVBoxLayout(&rv);
    l->setContentsMargins( 5, 5, 5, 5 );
    l->setSpacing( 5 );
    l->addWidget( new QLabel( QObject::tr( "Snapshot size:", "AWindow3D" ),
                              &rv ) );
    QWidget *hb = new QWidget( &rv );
    l->addWidget( hb );
    QHBoxLayout *hlay = new QHBoxLayout( hb );
    hlay->setSpacing( 10 );
    hlay->setContentsMargins( 0, 0, 0, 0 );
    QLineEdit *xed = new QLineEdit(QString::number(width), hb);
    xed->setValidator( new QIntValidator );
    hlay->addWidget( xed );
    hlay->addWidget( new QLabel("x", hb) );
    QLineEdit *yed = new QLineEdit(QString::number(height), hb);
    yed->setValidator( new QIntValidator );
    hlay->addWidget( yed );
    QWidget *hb2 = new QWidget( &rv );
    l->addWidget( hb2 );
    hlay = new QHBoxLayout( hb2 );
    hlay->setSpacing( 10 );
    hlay->setContentsMargins( 0, 0, 0, 0 );
    QPushButton *ok = new QPushButton(QObject::tr( "OK", "AWindow3D" ), hb2 );
    hlay->addWidget( ok );
    QPushButton *cc = new QPushButton(QObject::tr( "Cancel", "AWindow3D" ),
                                      hb2 );
    hlay->addWidget( cc );
    ok->setDefault(true);
    rv.connect( ok, SIGNAL( clicked() ), &rv, SLOT( accept() ) );
    rv.connect( cc, SIGNAL( clicked() ), &rv, SLOT( reject() ) );

    if( rv.exec() )
    {
      width = xed->text().toInt();
      height = yed->text().toInt();
      return true;
    }
    return false;
  }

}


void GLWidgetManager::saveContentsWithCustomSize()
{
  int w = width(), h = height();
  if( !askSize( w, h, dynamic_cast<QWidget *>( this ) ) )
    return;

  QStringList	names = fileAndFormat( "Save window image" );
  if( names.count() != 2 )
    {
      cout << "save aborted\n";
      return;
    }

  saveContents( names.first(), names.last(), w, h );
}


void GLWidgetManager::recordStart( const QString & basename,
                                   const QString & format,
                                   int width, int height )
{
  _pd->recordBaseName = basename;
  _pd->recordFormat = format;
  _pd->recordWidth = width;
  _pd->recordHeight = height;
  int	p = _pd->recordBaseName.lastIndexOf( '.' );
  if( p >= 0 )
  {
    _pd->recordSuffix
	    = _pd->recordBaseName.right( _pd->recordBaseName.length() - p );
    _pd->recordBaseName = _pd->recordBaseName.left( p );
    if( format.isEmpty() )
      _pd->recordFormat = formatFromName( _pd->recordBaseName );
  }
  else
    _pd->recordSuffix = "";
  cout << "record ON\n";
  _pd->record = true;
  _pd->recIndex = 0;
}


void GLWidgetManager::recordStart()
{
  QStringList	names = fileAndFormat( "Record window in images" );
  if( names.count() != 2 )
    {
      cout << "save aborted\n";
      return;
    }
  recordStart( names.first(), names.last() );
}


void GLWidgetManager::recordStartWithCustomSize()
{
  int w = width(), h = height();
  if( !askSize( w, h, dynamic_cast<QWidget *>( this ) ) )
    return;

  QStringList	names = fileAndFormat( "Record window in images" );
  if( names.count() != 2 )
  {
    cout << "save aborted\n";
    return;
  }
  recordStart( names.first(), names.last(), w, h );
}


void GLWidgetManager::recordStop()
{
  _pd->record = false;
}


void GLWidgetManager::setPreferredSize( int w, int h )
{
  _pd->prefSize = QSize( w, h );
}


void GLWidgetManager::project( int width, int height )
{
  if( width == 0 )
    width = _pd->glwidget->width();
  if( height == 0 )
    height = _pd->glwidget->height();

  // Note we don't use makeCurrent() here, because
  // we area always called from a function where the context has already been
  // set,
  // plus OpenGLWidger::makeCurrent() sets back its own framebuffer,
  // which is not always what we want to do (in snapshotImage() for instance)

  // Projection matrix: should be defined only at init time and when resizing
  float	w = width, h = height;
  float ratio = w / h;

  float	sizex = ( _pd->bmaxw[0] - _pd->bminw[0] ) / 2;
  float	sizey = ( _pd->bmaxw[1] - _pd->bminw[1] ) / 2;
  float oratio = ratio / sizex * sizey;
  if( oratio <= 1.0 )
    sizey /= oratio;
  else
    sizex *= oratio;
  sizex /= _pd->zoom;
  sizey /= _pd->zoom;

  Point3df		bmin, bmax;
  Transformation	t( 0, 0 );

  t.setQuaternion( quaternion() );
  t.invert();

  Point3df	bmino = _pd->bmino - _pd->center;
  Point3df	bmaxo = _pd->bmaxo - _pd->center;
  bmino[2] *= -1;
  bmaxo[2] *= -1;
  t.transformBoundingBox( bmino, bmaxo, bmin, bmax );
  // avoid losing far/near planes
  bmin[2] -= ( bmax[2] - bmin[2] ) * 0.01;
  bmax[2] += ( bmax[2] - bmin[2] ) * 0.01;

  //	viewport setup

  glMatrixMode( GL_PROJECTION );
  glLoadIdentity();
  if( _pd->perspective )
    {
      float pnear = -bmax[2], pfar = -bmin[2];
      if( !_pd->perspectiveAutoFarPlane )
      {
        pfar = _pd->perspectiveFarPlane;
        pnear = pfar * _pd->perspectiveNearPlaneRatio;
      }
      else
      {
        if( pnear <= 0 || pnear / pfar < _pd->perspectiveNearPlaneRatio )
        {
          if( pfar <= 0 )
            pnear = 1;
          else
            pnear = pfar * _pd->perspectiveNearPlaneRatio;
        }
        if( pfar < pnear )
          pfar = pnear * 10;
      }
      gluPerspective( _pd->perspectiveAngle, ratio, pnear, pfar );
    }
  else
    {
      //cout << "clip [ " << bmin[2] << ", " << bmax[2] << "]\n";
      //cout << "glWidget ortho : " << sizex*2 << " x " << sizey*2 << endl;
      glOrtho( -sizex, sizex, -sizey, sizey, -bmax[2], -bmin[2] );
    }

  // Modelview matrix: we now use the viewport coordinate system
  glMatrixMode(GL_MODELVIEW);
  glLoadIdentity();
}


float GLWidgetManager::perspectiveAngle() const
{
  return _pd->perspectiveAngle;
}


void GLWidgetManager::setPerspectiveAngle( float a )
{
  _pd->perspectiveAngle = a;
}


bool GLWidgetManager::perspectiveAutoFarPlane() const
{
  return _pd->perspectiveAutoFarPlane;
}


void GLWidgetManager::setPerspectiveAutoFarPlane( bool x )
{
  _pd->perspectiveAutoFarPlane = x;
}


float GLWidgetManager::perspectiveFarPlane() const
{
  // TODO calculate it if un auto mode
  return _pd->perspectiveFarPlane;
}


void GLWidgetManager::setPerspectiveFarPlane( float d )
{
  _pd->perspectiveFarPlane = d;
}


float GLWidgetManager::perspectiveNearPlane() const
{
  return _pd->perspectiveFarPlane * _pd->perspectiveNearPlaneRatio;
}


float GLWidgetManager::perspectiveNearPlaneRatio() const
{
  return _pd->perspectiveNearPlaneRatio;
}


void GLWidgetManager::setPerspectiveNearPlaneRatio( float d )
{
  _pd->perspectiveNearPlaneRatio = d;
}


void GLWidgetManager::setupView( int width, int height )
{
  if( width == 0 )
    width = _pd->glwidget->width();
  if( height == 0 )
    height = _pd->glwidget->height();

  project( width, height );
  // Modelview matrix: we only apply rotation for now!
  glLoadMatrixf( &_pd->rotation[0] );

  // Viewport to draw objects into
  QWindow *win = qglWidget()->window()->windowHandle();
  if( win )
  {
    width *= win->devicePixelRatio();
    height *= win->devicePixelRatio();
  }
  glViewport( 0, 0, width, height );

  // Modelview matrix: we can now apply translation and left-right mirroring
  glMatrixMode( GL_MODELVIEW );
  glScalef( _pd->invertX ? -1 : 1, _pd->invertY ? -1 : 1, _pd->invertZ ? -1 : 1 );
  glTranslatef( -_pd->center[0], -_pd->center[1], -_pd->center[2] );
}


bool GLWidgetManager::positionFromCursor( int x, int y, Point3df & position )
{
  _pd->glwidget->makeCurrent();

  glMatrixMode( GL_MODELVIEW );
  glPushMatrix();
  glMatrixMode( GL_PROJECTION );
  glPushMatrix();

  updateZBuffer();
  bindOtherFramebuffer( ZSelect );

  setupView();
  y = _pd->glwidget->height() - 1 - y;
  QWindow *win = qglWidget()->window()->windowHandle();
  if( win )
  {
    x = int( x * win->devicePixelRatio() );
    y = int( y * win->devicePixelRatio() );
  }
  // get z coordinate in the depth buffer
  GLfloat z = 2.;
  glGetError(); // flush any older error (should be done in a loop)
  glReadPixels( (GLint)x, (GLint) y, 1, 1, 
                GL_DEPTH_COMPONENT, GL_FLOAT, &z );

  glGetError(); // flush any error

  // if this z-buffer pixel still has its initial value,
  // we interpret it as being `background'
  // => take no action
  // not perfect, but should do the job...
  if (z >= 1.0) // initial value of the z-buffer
  {
    // hit background!
    //cout << "background\n";
    glMatrixMode( GL_PROJECTION );
    glPopMatrix();
    glMatrixMode( GL_MODELVIEW );
    glPopMatrix();
    restoreFramebuffer();
    return( false );
  }
  else
  {
    // from window coordinates to object coordinates
    // see "OpenGL programming Guide, Second Edition", p. 149
    GLint viewport[4];
    GLdouble mmatrix[16];
    GLdouble pmatrix[16];
    GLdouble wx, wy, wz;
    glGetIntegerv( GL_VIEWPORT, viewport );
    glGetDoublev( GL_MODELVIEW_MATRIX, mmatrix );
    glGetDoublev( GL_PROJECTION_MATRIX, pmatrix );
    gluUnProject( (GLdouble) x, (GLdouble) y, z,
                  mmatrix, pmatrix, viewport,
                  &wx, &wy, &wz);

    position = Point3df( wx, wy, wz );
    //cout << "readpixel position : " << position << endl;

    glMatrixMode( GL_PROJECTION );
    glPopMatrix();
    glMatrixMode( GL_MODELVIEW );
    glPopMatrix();
    restoreFramebuffer();
    return( true );
  }
}


Point3df GLWidgetManager::objectPositionFromWindow( const Point3df & winpos )
{
  _pd->glwidget->makeCurrent();
  glMatrixMode( GL_MODELVIEW );
  glPushMatrix();
  glMatrixMode( GL_PROJECTION );
  glPushMatrix();

  setupView();

  float y = _pd->glwidget->height() - 1 - winpos[1];

  // from window coordinates to object coordinates
  // see "OpenGL programming Guide, Second Edition", p. 149
  GLint viewport[4];
  GLdouble mmatrix[16];
  GLdouble pmatrix[16];
  GLdouble wx, wy, wz;
  glGetIntegerv( GL_VIEWPORT, viewport );
  glGetDoublev( GL_MODELVIEW_MATRIX, mmatrix );
  glGetDoublev( GL_PROJECTION_MATRIX, pmatrix );
  gluUnProject( winpos[0], y, winpos[2],
                mmatrix, pmatrix, viewport,
                &wx, &wy, &wz);

  Point3df position( wx, wy, wz );

  glMatrixMode( GL_PROJECTION );
  glPopMatrix();
  glMatrixMode( GL_MODELVIEW );
  glPopMatrix();

  return position;
}

bool GLWidgetManager::cursorFromPosition( const Point3df & position,
                                          Point3df & cursor )
{
  _pd->glwidget->makeCurrent();
  glMatrixMode( GL_MODELVIEW );
  glPushMatrix();
  glMatrixMode( GL_PROJECTION );
  glPushMatrix();

//   updateZBuffer();
  setupView();

  GLint viewport[4];
  GLdouble mmatrix[16];
  GLdouble pmatrix[16];
  GLdouble ox, oy, oz;
  glGetIntegerv( GL_VIEWPORT, viewport );
  glGetDoublev( GL_MODELVIEW_MATRIX, mmatrix );
  glGetDoublev( GL_PROJECTION_MATRIX, pmatrix );
  gluProject( (GLdouble) position[0], (GLdouble) position[1],
              (GLdouble) position[2],
              mmatrix, pmatrix, viewport,
              &ox, &oy, &oz);

  oy = _pd->glwidget->height() - 1 - oy;

  cursor[0] = ox;
  cursor[1] = oy;

  glMatrixMode( GL_PROJECTION );
  glPopMatrix();
  glMatrixMode( GL_MODELVIEW );
  glPopMatrix();

  return true;
}


void GLWidgetManager::copyBackBuffer2Texture(void)
{
  // cout << "copyBackBuffer2Texture\n";
  _pd->glwidget->makeCurrent();
  glMatrixMode( GL_MODELVIEW );
  glPushMatrix();
  glMatrixMode( GL_PROJECTION );
  glPushMatrix();

  bindOtherFramebuffer( PolygonSelect );
  setupView();

  AWindow3D *w3 = dynamic_cast<AWindow3D *> (aWindow());

  if (w3 && w3->surfpaintIsVisible())
  {
  // TODO : le rendu est fait sur l'object situé au centre de l'image (à améliorer)
    //AObject *obj = w3->objectAtCursorPosition(_pd->glwidget->width()/2,_pd->glwidget->height()/2);
    //AObject *obj = w3->objectAtCursorPosition(_pd->mouseX,_pd->mouseY);

    //le rendu est fait sur le dernier objet sélectionné de type ATexSurface

    AObject *obj = 0;
    string objtype;

    map< unsigned, set< AObject *> > sel = SelectFactory::factory()->selected ();
    map< unsigned, set< AObject *> >::iterator iter( sel.begin( ) ),last( sel.end( ) ) ;

    while( iter != last )
    {
      for( set<AObject*>::iterator it = iter->second.begin() ;
        it != iter->second.end() ; ++it )
      {
        if ((AObject::objectTypeName((*it)->type()) == "TEXTURED SURF."))
        {
          objtype = AObject::objectTypeName((*it)->type());
          obj = (*it);
          cout << obj << " " << (*it)->name() << "\n";
          break;
        }
      }
      ++iter ;
    }
    if( !obj )
    {
      set<AObject *> objs = w3->Objects();
      for( set<AObject*>::iterator it=objs.begin(), et=objs.end(); it!=et;
        ++it )
      {
        if ((AObject::objectTypeName((*it)->type()) == "TEXTURED SURF."))
        {
          objtype = AObject::objectTypeName((*it)->type());
          obj = (*it);
          cout << " " << (*it)->name() << "\n";
          break;
        }
      }
    }

    if (theAnatomist->userLevel() >= 3)
    {
      cout << "obj " << obj << endl;
      if( obj )
        cout << obj->name() << endl;
      cout << "mouseX " << _pd->mouseX << " mouseY " << _pd->mouseY << endl;
    }

    w3->renderSelectionBuffer(ViewState::glSELECTRENDER_POLYGON, obj);

    //glFlush(); // or glFinish() ?
    glFinish();
    bindOtherFramebuffer( GLWidgetManager::PolygonSelect );
    glReadBuffer( GL_BACK);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);

    unsigned long bufsz = _pd->glwidget->width() * _pd->glwidget->height() * 3;

    //if (theAnatomist->userLevel() >= 3)
    // cout << "back buffer size: " << _pd->backBufferTexture.size() << ", needs: "<< _pd->glwidget->width() << " x " << _pd->glwidget->height() << " x 3 = " << bufsz << endl;

    if( bufsz != _pd->backBufferTexture.size() )
      _pd->backBufferTexture.resize( bufsz );

    GLint width = _pd->glwidget->width();
    GLint height = _pd->glwidget->height();
    QWindow *win = qglWidget()->window()->windowHandle();
    if( win )
    {
      width *= win->devicePixelRatio();
      height *= win->devicePixelRatio();
    }
    glReadPixels(0, 0, width, height, GL_RGB, GL_UNSIGNED_BYTE,
                 &_pd->backBufferTexture[0] );

    //glFinish();
  }

  _pd->resized = false;

  glMatrixMode( GL_PROJECTION );
  glPopMatrix();
  glMatrixMode( GL_MODELVIEW );
  glPopMatrix();
}

void GLWidgetManager::readBackBuffer( int x, int y, GLubyte & red,
                                      GLubyte & green, GLubyte & blue )
{
  _pd->glwidget->makeCurrent();
  bindOtherFramebuffer( ObjectSelect );
  glMatrixMode( GL_MODELVIEW );
  glPushMatrix();
  glMatrixMode( GL_PROJECTION );
  glPushMatrix();

  setupView();
  glFlush(); // or glFinish() ?
  glReadBuffer( GL_BACK );
  GLubyte rgba[4];
  QWindow *win = qglWidget()->window()->windowHandle();
  if( win )
  {
    x *= win->devicePixelRatio();
    y *= win->devicePixelRatio();
  }
  glReadPixels( x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, rgba );
  red = rgba[0];
  green = rgba[1];
  blue = rgba[2];

  glMatrixMode( GL_PROJECTION );
  glPopMatrix();
  glMatrixMode( GL_MODELVIEW );
  glPopMatrix();
}

GLubyte* GLWidgetManager::getTextureFromBackBuffer()
{
  return &_pd->backBufferTexture[0];
}

bool GLWidgetManager::translateCursorPosition( float x, float y,
                                               Point3df & position )
{
  Point3df	sz = windowBoundingMax() - windowBoundingMin();
  float oratio = float(_pd->glwidget->width()) / _pd->glwidget->height() / sz[0]
      * sz[1];
  if( oratio <= 1 )
    {
      x *= sz[0] / _pd->glwidget->width();
      y *= sz[1] / _pd->glwidget->height() / oratio;
    }
  else
    {
      x *= sz[0] / _pd->glwidget->width() * oratio;
      y *= sz[1] / _pd->glwidget->height();
    }
  x /= zoom();
  y /= zoom();
  position = quaternion().transform( Point3df( x, y, 0 ) );
  if( invertedZ() )
    position[2] *= -1;	// indirect referential

  return true;
}


void GLWidgetManager::gestureEvent( QGestureEvent * event )
{
  // cout << "GLWidgetManager::gestureEvent\n";
  controlSwitch()->gestureEvent( event );
}


void GLWidgetManager::touchEvent( QTouchEvent * event )
{
  // cout << "GLWidgetManager::touchEvent\n";
  controlSwitch()->touchEvent( event );
}


void GLWidgetManager::mousePressEvent( QMouseEvent* ev )
{
  //cout << "GLWidgetManager::mousePressEvent\n";
  _pd->mouseX = ev->x();
  _pd->mouseY = ev->y();

  if (ev->buttons() == Qt::LeftButton && _pd->resized)
    copyBackBuffer2Texture();

  controlSwitch()->mousePressEvent( ev );
#
}


void GLWidgetManager::mouseReleaseEvent( QMouseEvent* ev )
{
//  cout << "GLWidgetManager::mouseReleaseEvent\n";
//  cout << "button : " << (int) ev->button() << endl;
//  cout << "state  : " << (int) ev->state() << endl;

  // WARNING what is that button 4 / modifiers 4 ??
  if ((ev->button() == 4) && (ev->modifiers() == 4))
    copyBackBuffer2Texture();

  controlSwitch()->mouseReleaseEvent( ev );
}


void GLWidgetManager::mouseDoubleClickEvent( QMouseEvent* ev )
{
  _pd->mouseX = ev->x();
  _pd->mouseY = ev->y();

  if (ev->buttons() == Qt::LeftButton && _pd->resized)
    copyBackBuffer2Texture();

  controlSwitch()->mouseDoubleClickEvent( ev );
}


void GLWidgetManager::mouseMoveEvent( QMouseEvent* ev )
{
//  cout << "GLWidgetManager::mouseMoveEvent\n";
//  cout << "button : " << (int) ev->button() << endl;
//  cout << "state  : " << (int) ev->state() << endl;
  controlSwitch()->mouseMoveEvent( ev );
}


void GLWidgetManager::keyPressEvent( QKeyEvent* ev )
{
  /* cout << "GLWidgetManager::keyPressEvent\n";
  cout << "key   : " << ev->key() << endl;
  cout << "state : " << (int) ev->state() << endl; */
  _pd->lastkeypress_for_qt_bug = ev->key();
  controlSwitch()->keyPressEvent( ev );
}


void GLWidgetManager::keyReleaseEvent( QKeyEvent* ev )
{
  /* cout << "GLWidgetManager::keyReleaseEvent\n";
  cout << "key   : " << ev->key() << endl;
  cout << "state : " << (int) ev->state() << endl; */
  if( ev->key() == 0 )
  {
    // cout << "qtbug. taking " << _pd->lastkeypress_for_qt_bug << endl;
    QKeyEvent	e( ev->type(), _pd->lastkeypress_for_qt_bug, ev->modifiers(),
                  ev->text(), ev->isAutoRepeat(), ev->count() );
    controlSwitch()->keyReleaseEvent( &e );
  }
  else
    controlSwitch()->keyReleaseEvent( ev );
}


void GLWidgetManager::wheelEvent( QWheelEvent* ev )
{
//  cout << "wheelEvent glwidget \n" ;
  controlSwitch()->wheelEvent( ev );
}


string GLWidgetManager::name() const
{
  return( "QAGLWidget" );
}


void GLWidgetManager::setZoom( float z )
{
  _pd->zoom = z;
  _pd->resized = true;
  if( _pd->righteye )
    _pd->righteye->setZoom( z );
}


float GLWidgetManager::zoom() const
{
  return( _pd->zoom );
}


const Quaternion & GLWidgetManager::quaternion() const
{
  return( _pd->quaternion );
}


void GLWidgetManager::setQuaternion( const Point4df & q )
{
  if( _pd->righteye )
  {
    Quaternion qr( q );
    qr *= _pd->quaternion.inverse();
    _pd->righteye->setQuaternion( qr * _pd->righteye->quaternion() );
  }
  if( _pd->quaternion.vector() != q )
  {
    _pd->quaternion = q;
    _pd->buildRotationMatrix();
    _pd->resized = true;
    _pd->cameraChanged = true;
  }
}


void GLWidgetManager::setQuaternion( const Quaternion & q )
{
  if( _pd->righteye )
  {
    _pd->righteye->setQuaternion( q * _pd->quaternion.inverse()
                                * _pd->righteye->quaternion() );
  }
  if( _pd->quaternion.vector() != q.vector() )
  {
    _pd->quaternion = q;
    _pd->buildRotationMatrix();
    _pd->resized = true;
    _pd->cameraChanged = true;
  }
}


const float* GLWidgetManager::rotation() const
{
  return( &_pd->rotation[0] );
}


bool GLWidgetManager::invertedX() const
{
  return( _pd->invertX );
}


bool GLWidgetManager::invertedY() const
{
  return( _pd->invertY );
}


bool GLWidgetManager::invertedZ() const
{
  return( _pd->invertZ );
}


void GLWidgetManager::setXDirection( bool inv )
{
  _pd->invertX = inv;
  _pd->resized = true;
}


void GLWidgetManager::setYDirection( bool inv )
{
  _pd->invertY = inv;
  _pd->resized = true;
}


void GLWidgetManager::setZDirection( bool inv )
{
  _pd->invertZ = inv;
  _pd->resized = true;
}


void GLWidgetManager::setRotationCenter( const Point3df & c )
{
  _pd->autocenter = false;
  if( _pd->righteye )
  {
    _pd->righteye->setRotationCenter( c + _pd->righteye->rotationCenter()
                                    - _pd->center );
    _pd->center = c;
  }
  else
    _pd->center = c;
  _pd->resized = true;
}


Point3df GLWidgetManager::rotationCenter() const
{
  return( _pd->center );
}


bool GLWidgetManager::perspectiveEnabled() const
{
  return( _pd->perspective );
}


void GLWidgetManager::enablePerspective( bool p )
{
  _pd->perspective = p;
  _pd->resized = true;
}


void GLWidgetManager::setAutoCentering( bool x )
{
  _pd->autocenter = x;
  if( x )
    _pd->setAutoCenter();
  if( _pd->righteye )
    _pd->righteye->setAutoCentering( x );
}


QSize GLWidgetManager::minimumSizeHint() const
{
  if( _pd->minSizeHint == QSize( 0, 0 ) )
  {
#ifdef ANA_USE_QOPENGLWIDGET
    if( dynamic_cast<const QOpenGLWidget *>( this ) == _pd->glwidget )
      return _pd->glwidget->QOpenGLWidget::minimumSizeHint();
#else
     if( dynamic_cast<const QGLWidget *>( this ) == _pd->glwidget )
      return _pd->glwidget->QGLWidget::minimumSizeHint();
#endif
   else
      return _pd->glwidget->minimumSizeHint();
  }
  return( _pd->minSizeHint );
}


void GLWidgetManager::setMinimumSizeHint( const QSize & sz )
{
  _pd->minSizeHint = sz;
}


void GLWidgetManager::setOtherBuffersSaveMode( int mode )
{
  _pd->otherbuffers = mode;
}


int GLWidgetManager::otherBuffersSaveMode() const
{
  return _pd->otherbuffers;
}


void GLWidgetManager::focusInEvent( QFocusEvent * )
{
}


void GLWidgetManager::focusOutEvent( QFocusEvent * )
{
}


GLWidgetManager* GLWidgetManager::rightEye()
{
  return _pd->righteye;
}


GLWidgetManager* GLWidgetManager::leftEye()
{
  return _pd->lefteye;
}


void GLWidgetManager::setRightEye( GLWidgetManager* w )
{
  if( _pd->righteye == w )
    return;
  if( _pd->righteye )
    _pd->righteye->setLeftEye( 0 );
  _pd->righteye = w;
  if( w )
    w->setLeftEye( this );
}


void GLWidgetManager::setLeftEye( GLWidgetManager* w )
{
  if( _pd->lefteye == w )
    return;
  if( _pd->lefteye && w )
    _pd->lefteye->setRightEye( 0 );
  _pd->lefteye = w;
}


const AWindow* GLWidgetManager::aWindow() const
{
  return View::aWindow();
}

AWindow* GLWidgetManager::aWindow()
{
  return View::aWindow();
}


bool GLWidgetManager::recording() const
{
  return _pd->record;
}


bool GLWidgetManager::hasCameraChanged() const
{
  return _pd->cameraChanged;
}

bool GLWidgetManager::useDepthPeeling() const
{
  return _pd->useDepthPeeling;
}

void GLWidgetManager::setUseDepthPeeling( bool use )
{
  bool old = _pd->useDepthPeeling;
  if( _pd->depthpeelallowed )
    _pd->useDepthPeeling = use;
  else
    _pd->useDepthPeeling = false;

  // depth peeling is a window shader effect: keep the effect list in sync
  if( _pd->useDepthPeeling )
    _pd->windowModules.insert( shadermodules::DepthPeeling );
  else
    _pd->windowModules.erase( shadermodules::DepthPeeling );

  if( _pd->useDepthPeeling != old )
  {
    clearTexturesAndFBOs();
    initTextures();
    initFBOs();
    createFullScreenQuad();
  }
}


const std::set<std::string> & GLWidgetManager::windowShaderModules() const
{
  return _pd->windowModules;
}


void GLWidgetManager::addWindowShaderModule( const std::string & name )
{
  // depth peeling also needs its layers: go through setUseDepthPeeling()
  if( name == shadermodules::DepthPeeling )
    setUseDepthPeeling( true );
  else
    _pd->windowModules.insert( name );
}


void GLWidgetManager::removeWindowShaderModule( const std::string & name )
{
  if( name == shadermodules::DepthPeeling )
    setUseDepthPeeling( false );
  else
    _pd->windowModules.erase( name );
}


std::vector<float> GLWidgetManager::windowShaderParameter(
  const std::string & module, const std::string & parameter ) const
{
  // the number of depth peeling layers is stored as nbLayers()
  if( module == shadermodules::DepthPeeling && parameter == "layers" )
    return { float( _pd->nbLayers ) };

  auto im = _pd->windowParameters.find( module );
  if( im != _pd->windowParameters.end() )
  {
    auto ip = im->second.find( parameter );
    if( ip != im->second.end() )
      return ip->second;
  }

  // not set by the user: window default
  auto id = _pd->windowParameterDefaults.find( module );
  if( id != _pd->windowParameterDefaults.end() )
  {
    auto ip = id->second.find( parameter );
    if( ip != id->second.end() )
      return ip->second;
  }

  // default declared by the module
  carto::rc_ptr<IShaderModule> mod = ShaderModuleRegistry::module( module );
  if( !mod.isNull() )
    for( const ShaderParameter & p : mod->parameters() )
      if( p.name == parameter )
        return p.defaultValue;
  return std::vector<float>();
}


void GLWidgetManager::setWindowShaderParameter(
  const std::string & module, const std::string & parameter,
  const std::vector<float> & value )
{
  // the number of depth peeling layers is not a shader value but the number
  // of layer textures: setNbLayers() reallocates them (empty: default)
  if( module == shadermodules::DepthPeeling && parameter == "layers" )
  {
    int n = value.empty() ? 8 : int( value[0] + 0.5f );
    if( n != _pd->nbLayers )
      setNbLayers( n );
    return;
  }

  if( value.empty() )
  {
    auto im = _pd->windowParameters.find( module );
    if( im != _pd->windowParameters.end() )
    {
      im->second.erase( parameter );
      if( im->second.empty() )
        _pd->windowParameters.erase( im );
    }
  }
  else
    _pd->windowParameters[ module ][ parameter ] = value;
}

void GLWidgetManager::setWindowShaderParameterDefault(
  const std::string & module, const std::string & parameter,
  const std::vector<float> & value )
{
  if( value.empty() )
  {
    auto im = _pd->windowParameterDefaults.find( module );
    if( im != _pd->windowParameterDefaults.end() )
    {
      im->second.erase( parameter );
      if( im->second.empty() )
        _pd->windowParameterDefaults.erase( im );
    }
  }
  else
    _pd->windowParameterDefaults[ module ][ parameter ] = value;
}


bool GLWidgetManager::hasWindowShaderParameter(
  const std::string & module, const std::string & parameter ) const
{
  auto im = _pd->windowParameters.find( module );
  return im != _pd->windowParameters.end() && im->second.count( parameter );
}


int GLWidgetManager::nbLayers() const
{
  return _pd->nbLayers;
}

int GLWidgetManager::currentLayer() const
{
  return _pd->currentLayer;
}

void GLWidgetManager::setCurrentLayer( int n )
{
  if( n < 0 || n >= _pd->nbLayers )
    n = 0;
  _pd->currentLayer = n;
}

int GLWidgetManager::depthPeelingUnitTexture() const
{
  return _pd->depthPeelingUnitTexture;
}

void GLWidgetManager::setDepthPeelingUnitTexture( int unit )
{
  // keep it (and the key unit, just below) away from the object texture
  // units and their filler samplers, see anatomist::textureunits
  if( unit <= textureunits::LastPlugin + 1 )
    unit = textureunits::DepthPeeling;
  _pd->depthPeelingUnitTexture = unit;
}

void GLWidgetManager::setNbLayers( int n )
{
  // blend.fs composites at most 16 layers
  n = std::max( 1, std::min( n, 16 ) );
  _pd->nbLayers = n;
  clearTexturesAndFBOs();
  initTextures();
  initFBOs();
  createFullScreenQuad();
}

int GLWidgetManager::depthPeelingKeyUnitTexture() const
{
  // next to the depth texture unit, never on the same one
  int unit = _pd->depthPeelingUnitTexture;
  return unit > 0 ? unit - 1 : unit + 1;
}

int GLWidgetManager::depthPeelingOpaqueFirst() const
{
  // parameter "opaqueFirst" of the depth peeling module (Shader tab of the
  // window settings): 0 transparent first, 1 opaque first
  std::vector<float> v
    = windowShaderParameter( shadermodules::DepthPeeling, "opaqueFirst" );
  return !v.empty() && v[0] != 0.f ? 1 : 0;
}

ClipPlaneState& GLWidgetManager::clipState() const
{
  return _pd->clipState;
}

void GLWidgetManager::setClipState( const ClipPlaneState& state )
{
  _pd->clipState = state;
}

FogParameters& GLWidgetManager::fogParameters() const
{
  return _pd->fogParameters;
}

void GLWidgetManager::setFogParameters( const FogParameters& params )
{
  _pd->fogParameters = params;
}


void GLWidgetManager::texToPng()
{
  int width = this->width();
  int height = this->height();
  // for( int i = 0; i < _pd->nbLayers; ++i )
  // {
  //   {
  //   //color texture
  //   std::vector<unsigned char> colorPixels(width * height * 4); // RGBA8

  //   _pd->colorTextures[i]->bind();
  //   glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, colorPixels.data());
  //   _pd->colorTextures[i]->release();

  //   QImage image(colorPixels.data(), width, height, QImage::Format_RGBA8888);
  //   image = image.mirrored();

  //   std::list<std::string> path =  carto::Paths::findResourceFiles("shaders/templates", "anatomist",theAnatomist->libraryVersionString());
  //   if( path.empty() )
  //   {
  //     cerr << "Error: cannot find the templates directory for saving textures.\n";
  //     return;
  //   }
  //   QString filename = QString::fromStdString(path.front()+ "/colorTexture_" + std::to_string(i) + ".png") ;
  //   image.save(filename);
  //   }

    {
      // default framebuffer texture
      restoreFramebuffer();
      std::vector<unsigned char> defaultFramebufferPixels(width * height * 4); // RGBA8
      //glReadBuffer(GL_BACK);
      glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, defaultFramebufferPixels.data());
      QImage image(defaultFramebufferPixels.data(), width, height, QImage::Format_RGBA8888);
      image = image.mirrored();
      std::list<std::string> path =  carto::Paths::findResourceFiles("shaders/templates", "anatomist",theAnatomist->libraryVersionString());
      if( path.empty() )
      {
        cerr << "Error: cannot find the templates directory for saving textures.\n";
        return;
      }
      QString filename = QString::fromStdString(path.front()+ "/defaultFramebufferTexture.png") ;
      image.save(filename);
    }


    {
      // back buffer texture
      bindOtherFramebuffer( ObjectSelect );
      std::vector<unsigned char> backBufferPixels(width * height * 4); // RGB8
      glReadBuffer(GL_BACK);
      glPixelStorei(GL_PACK_ALIGNMENT, 1);
      glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, backBufferPixels.data());
      QImage image(backBufferPixels.data(), width, height, QImage::Format_RGBA8888);
      image = image.mirrored();
      std::list<std::string> path =  carto::Paths::findResourceFiles("shaders/templates", "anatomist",theAnatomist->libraryVersionString());
      if( path.empty() )
      {
        cerr << "Error: cannot find the templates directory for saving textures.\n";
        return;
      }
      QString filename = QString::fromStdString(path.front()+ "/backBufferTexture.png") ;
      image.save(filename);
      restoreFramebuffer();
    }
  // }
}

void GLWidgetManager::deviceSize( int & w, int & h ) const
{
  w = _pd->glwidget->width();
  h = _pd->glwidget->height();
  QWindow *win = _pd->glwidget->window()->windowHandle();
  if( win )
  {
    w *= win->devicePixelRatio();
    h *= win->devicePixelRatio();
  }
}


QOpenGLTexture* GLWidgetManager::makeLayerTexture( int w, int h, int format )
{
  QOpenGLTexture::TextureFormat tformat
    = static_cast<QOpenGLTexture::TextureFormat>( format );
  QOpenGLTexture* tex = new QOpenGLTexture( QOpenGLTexture::Target2D );
  tex->create();
  tex->setSize( w, h );
  tex->setFormat( tformat );
  tex->setMinMagFilters( QOpenGLTexture::Nearest, QOpenGLTexture::Nearest );
  tex->setWrapMode( QOpenGLTexture::ClampToEdge );
  if( tformat == QOpenGLTexture::RG32U )
    // integer formats need an integer pixel format
    tex->allocateStorage( QOpenGLTexture::RG_Integer, QOpenGLTexture::UInt32 );
  else
    tex->allocateStorage();
  return tex;
}


void GLWidgetManager::attachLayer( QOpenGLFramebufferObject* fbo,
                                   QOpenGLTexture* color, QOpenGLTexture* key,
                                   QOpenGLTexture* depth )
{
  fbo->bind();
  glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                          GL_TEXTURE_2D, color->textureId(), 0 );
  glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1,
                          GL_TEXTURE_2D, key->textureId(), 0 );
  glFramebufferTexture2D( GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                          GL_TEXTURE_2D, depth->textureId(), 0 );
  // draw buffers are FBO state: set once, kept across rebinds
  const GLenum buffers[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };
  glDrawBuffers( 2, buffers );
}


void GLAPIENTRY GLWidgetManager::glDebugCallback( GLenum, GLenum type,
                                                  GLuint, GLenum, GLsizei,
                                                  const GLchar* message,
                                                  const void* )
{
  if( type == GL_DEBUG_TYPE_ERROR )
    std::cerr << "GL ERROR: " << message << std::endl; // gdb breakpoint here
}