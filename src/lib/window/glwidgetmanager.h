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


#ifndef ANATOMIST_WINDOW_GLWIDGETMANAGER_H
#define ANATOMIST_WINDOW_GLWIDGETMANAGER_H

#include <anatomist/controler/view.h>
#include <anatomist/primitive/primitiveTypes.h>
#include <anatomist/window/viewstate.h>
#include <map>
#include <set>
#include <string>
#include <vector>

#ifdef ANA_USE_QOPENGLWIDGET
#include <QOpenGLWidget>
#else
#include <QtOpenGL/QGLWidget>
#endif
class QGestureEvent;
class QTouchEvent;
class QOpenGLTexture;
class QOpenGLFramebufferObject;


namespace aims
{
  class Quaternion;
}

class GLWidgetManager_Private_QObject;

namespace anatomist
{
  class AWindow;

  namespace internal
  {
    class AGraphicsView;
  }

  struct ClipPlaneState
  {
    GLdouble plane0[4] = {};
    GLdouble plane1[4] = {};
    int activePlanes = 0;
  };

  struct FogParameters
  {
    bool hasFog = true;
    float fogDensity = 0.0f;
    GLfloat fogColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
  };

  /** Base class for OpenGL-rendering widget. Actually this is *not* a
  QWidget (or a QGLWidget) since in some cases we need to separate this
  implementation from the actual Qt widget which can be an inherited one.
  */
  class GLWidgetManager : public anatomist::View
  {
  public:
    enum DrawMode
    {
      Normal,
      ZSelect,
      ObjectSelect,
      ObjectsSelect,
      PolygonSelect
    };

    virtual QSize sizeHint() const;
    virtual QSize minimumSizeHint() const;

    virtual void updateGL();
    void renderBackBuffer( ViewState::glSelectRenderMode selectmode );
    void copyBackBuffer2Texture(void);
    /// basically calls paintGL()
    virtual void paintScene();

    virtual void initializeGL();
    virtual void resizeGL( int w, int h );
    virtual void paintGL();
    virtual void gestureEvent( QGestureEvent *event );
    virtual void touchEvent( QTouchEvent *event );
    virtual void mousePressEvent( QMouseEvent* me );
    virtual void mouseReleaseEvent( QMouseEvent* me );
    virtual void mouseMoveEvent( QMouseEvent* me );
    virtual void mouseDoubleClickEvent( QMouseEvent * );
    virtual void keyPressEvent( QKeyEvent* ev );
    virtual void keyReleaseEvent( QKeyEvent* ev );
    virtual void focusInEvent( QFocusEvent * );
    virtual void focusOutEvent( QFocusEvent * );
    virtual void wheelEvent( QWheelEvent * );

  public:
    // this private structure is public because it's used by internal functions
    struct Private;
    friend class ::GLWidgetManager_Private_QObject;

#ifdef ANA_USE_QOPENGLWIDGET
    GLWidgetManager( anatomist::AWindow* win, QOpenGLWidget* widget );
#else
    GLWidgetManager( anatomist::AWindow* win, QGLWidget* widget );
#endif
    virtual ~GLWidgetManager();

#ifdef ANA_USE_QOPENGLWIDGET
    QOpenGLWidget* qglWidget();
#else
    QGLWidget* qglWidget();
#endif
    /** this QObject is used for slots: updateZBuffer, saveContents,
    recordStart, recordStop */
    QObject* qobject();

    anatomist::GLPrimitives permanentPrimitives() const;
    anatomist::GLPrimitives tempPrimitives() const;
    anatomist::GLPrimitives& permanentPrimitivesRef();
    anatomist::GLPrimitives& tempPrimitivesRef();

    void setSelectionPrimitives( const anatomist::GLPrimitives & li );
    anatomist::GLPrimitives selectionPrimitives() const;
    anatomist::GLPrimitives& selectionPrimitivesRef();
    void setSelectionPass( bool x );
    bool isSelectionPass() const;

    void setFlatShading( bool x );
    bool isFlatShading() const;
    void setOutlinedRendering( bool x );
    bool isOutlinedRendering() const;
    FogParameters& fogParameters() const;
    void setFogParameters( const FogParameters& params );

    void clearLists();
    /** set objects extrema, this also automatically sets the window bounding 
        box */
    void setExtrema( const Point3df & bmin, const Point3df & bmax );
    /// set window extrema (in the local orientation)
    void setWindowExtrema( const Point3df & bmin, const Point3df & bmax );
    Point3df boundingMin() const;
    Point3df boundingMax() const;
    Point3df windowBoundingMin() const;
    Point3df windowBoundingMax() const;
    void setLightGLList( GLuint l );
    GLuint lightGLList() const;
    void setPreferredSize( int, int );
    void setMinimumSizeHint( const QSize & );
    virtual bool positionFromCursor( int x, int y, Point3df & position );
    virtual bool cursorFromPosition( const Point3df & position, Point3df & cursor );
    virtual Point3df objectPositionFromWindow( const Point3df & winpos );
    virtual void readBackBuffer( int x, int y, GLubyte & red, GLubyte & green,
                                 GLubyte & blue );
    GLubyte* getTextureFromBackBuffer();
    virtual bool translateCursorPosition( float x, float y,
                                          Point3df & position );

    virtual std::string name() const;
    void setZoom( float z );
    float zoom() const;
    /** The quaternion rotates the initial eye direction (0, 0, 1) into the
        view coordinates, before Z axis inversion. */
    const aims::Quaternion & quaternion() const;
    void setQuaternion( const Point4df & q );
    void setQuaternion( const  aims::Quaternion & q );
    const float* rotation() const;
    void setXDirection( bool invert );
    void setYDirection( bool invert );
    void setZDirection( bool invert );
    bool invertedX() const;
    bool invertedY() const;
    bool invertedZ() const;
    void setRotationCenter( const Point3df & );
    Point3df rotationCenter() const;
    bool perspectiveEnabled() const;
    void enablePerspective( bool );
    float perspectiveAngle() const;
    void setPerspectiveAngle( float a );
    bool perspectiveAutoFarPlane() const;
    void setPerspectiveAutoFarPlane( bool x );
    float perspectiveFarPlane() const;
    void setPerspectiveFarPlane( float d );
    float perspectiveNearPlane() const;
    float perspectiveNearPlaneRatio() const;
    void setPerspectiveNearPlaneRatio( float d );
    void setAutoCentering( bool );
    bool autoCentering() const;
    virtual void recordStart( const QString & basename, 
                              const QString & format = QString(),
                              int width=0, int height=0 );
    void saveContents( const QString & filename, const QString & format,
                       int width=0, int height=0 );
    QImage snapshotImage( int bufmode, int width=0, int height=0 );
    void saveOtherBuffer( const QString & filename,
                          const QString & format, int mode,
                          int width=0, int height=0 );
    void setOtherBuffersSaveMode( int mode );
    int otherBuffersSaveMode() const;

    bool hasTransparentObjects() const;
    void setTransparentObjects( bool );
    bool depthPeelingAllowed() const;
    unsigned numTextureUnits() const;
    bool recording() const;

#ifdef ANA_USE_QOPENGLWIDGET
    static QOpenGLWidget* sharedWidget();
#else
    static QGLWidget* sharedWidget();
#endif
    void setBackgroundAlpha( float a );

    GLWidgetManager* rightEye();
    GLWidgetManager* leftEye();
    void setRightEye( GLWidgetManager* );
    void setLeftEye( GLWidgetManager* );

    AWindow * aWindow();
    const AWindow * aWindow() const;

    virtual int width() = 0;
    virtual int height() = 0;
  // public slots:

    virtual void saveContents();
    void saveContentsWithCustomSize();
    virtual void recordStart();
    void recordStartWithCustomSize();
    virtual void recordStop();

    bool hasCameraChanged() const;
    void bindOtherFramebuffer( DrawMode m );
    void restoreFramebuffer();
    void resizeOtherFramebuffers( int w, int h );

    void initTextures();
    void initFBOs();
    void createFullScreenQuad();
    void drawFullScreenQuad();
    void blendPass();
    void depthPeeling(anatomist::GLPrimitives* pl);
    bool useDepthPeeling() const;
    void setUseDepthPeeling( bool use );
        /** Window shader effects: modules added to the program of every object
        drawn in this window, on top of the object's own modules (see
        IShaderModule, RenderContext::programKey()). Depth peeling and fog
        are such effects; plugins may add theirs.
        After a change, the window must be refreshed (AWindow::Refresh()),
        since the programs change. */
    const std::set<std::string> & windowShaderModules() const;
    /** Adds an effect. anatomist.depthPeeling goes through
        setUseDepthPeeling(), which also creates its layers. */
    void addWindowShaderModule( const std::string & name );
    void removeWindowShaderModule( const std::string & name );

    /** Value of a parameter of a window effect: the value set by
        setWindowShaderParameter() (the user's choice), or else the one set
        by setWindowShaderParameterDefault() (the window's), or else the
        module default. */
    std::vector<float> windowShaderParameter( const std::string & module,
                                              const std::string & parameter )
      const;
    /** Sets the value of a parameter of a window effect (an empty value
        goes back to the default). Takes effect at the next repaint. */
    void setWindowShaderParameter( const std::string & module,
                                   const std::string & parameter,
                                   const std::vector<float> & value );
    /** Window default of a parameter of a window effect, used while the
        user has set no value: e.g. the fog color follows the background
        color (RenderContext::setupOpenGLState()) until a color is chosen
        in the Shader tab. An empty value removes it. */
    void setWindowShaderParameterDefault( const std::string & module,
                                          const std::string & parameter,
                                          const std::vector<float> & value );
    /// true if the user has set a value (setWindowShaderParameter())
    bool hasWindowShaderParameter( const std::string & module,
                                   const std::string & parameter ) const;
    /** Number of depth peeling layers, 1 to 16. Also the "layers" parameter
        of the depth peeling module (windowShaderParameter()). */
    int nbLayers() const;
    void setNbLayers( int n );
    int currentLayer() const;
    void setCurrentLayer( int n );
    int depthPeelingUnitTexture() const;
    void setDepthPeelingUnitTexture( int unit );
    int depthPeelingKeyUnitTexture() const;
    int depthPeelingOpaqueFirst() const;
    ClipPlaneState& clipState() const;
    void setClipState( const ClipPlaneState& state );
    void texToPng();
    void clearTexturesAndFBOs();
    void resizeTexturesAndFBOs( int w, int h );

    /// QGraphicsView needs to call event methods
    friend class anatomist::internal::AGraphicsView;

  protected:
    virtual void project( int virtualWidth=0, int virtualHeight=0 );
    virtual void setupView( int virtualWidth=0, int virtualHeight=0 );
    void drawObjects( DrawMode m = Normal , anatomist::GLPrimitives* pl = 0 );
    /** Virtual width and height are used to perform off-screen rendering.
        They are used only in the context of a framebuffer.
    */
    virtual void paintGL( DrawMode m, int virtualWidth=0, int virtualHeight=0 );
    void record();

        /// Widget size in device pixels, as used by glViewport() in paintGL()
    void deviceSize( int & w, int & h ) const;

    /** Allocates a depth peeling layer texture (nearest filtering, clamped).
        Integer formats (tie-break keys) get an integer pixel format.
    */
    static QOpenGLTexture* makeLayerTexture( int w, int h, int format );

    /** Attaches a layer's color, key and depth textures to its FBO and sets
        both draw buffers. Leaves the FBO bound.
    */
    static void attachLayer( QOpenGLFramebufferObject* fbo,
                             QOpenGLTexture* color, QOpenGLTexture* key,
                             QOpenGLTexture* depth );

    /// GL_DEBUG_OUTPUT callback: prints GL errors (handy gdb breakpoint)
    static void GLAPIENTRY glDebugCallback( GLenum source, GLenum type,
                                            GLuint id, GLenum severity,
                                            GLsizei length,
                                            const GLchar* message,
                                            const void* userParam );

    // anatomist::GLPrimitives _primitives;
    anatomist::GLPrimitives _permanentprimitives;
    anatomist::GLPrimitives _tempprimitives;
    anatomist::GLPrimitives _selectprimitives;

    virtual void updateZBuffer();
    bool isZBufferUpToDate() const;
    void setZBufferUpdated( bool );
    void stopZBufferTimer();
    bool isRGBBufferUpToDate() const;
    void setRGBBufferUpdated( bool );

    void setUniformOutlinedRendering( bool x );
    


  private:
    Private *_pd;
  };

};


/// private internal class
class GLWidgetManager_Private_QObject : public QObject
{
  Q_OBJECT

public:
  GLWidgetManager_Private_QObject( QObject* parent,
                                    anatomist::GLWidgetManager* man );
  virtual ~GLWidgetManager_Private_QObject();

public slots:
  void saveContents();
  void saveContentsWithCustomSize();
  void recordStart();
  void recordStartWithCustomSize();
  void recordStop();

protected slots:
  void updateZBuffer();

private:
  anatomist::GLWidgetManager *_manager;
};


#endif
