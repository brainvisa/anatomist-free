#include <anatomist/window/volumeRenderingWindow.h>
#include <anatomist/mobject/VObject.h>
#include <anatomist/application/Anatomist.h>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QSlider>
#include <QVBoxLayout>
#include <cmath>

using namespace anatomist;
using namespace std;

/* Qt notes:
   - connect( widget, &Class::signal, this, lambda ) calls the lambda on each
     signal; the connection goes away with this window;
   - setCurrentIndex() and setValue() emit their signals too: _operating is
     set while the code itself updates the controls, so that the handlers
     ignore those;
   - the class has no Q_OBJECT macro (no signal or slot of its own): no moc
     step is needed. */

VolumeRenderingWindow::VolumeRenderingWindow( const set<VObject *> & objs,
                                              QWidget *parent )
  : QWidget( parent ? parent : theAnatomist->getQWidgetAncestor(),
             Qt::Window )
{
  setAttribute( Qt::WA_DeleteOnClose );
  setObjectName( "volumeRenderingProperties" );
  for( VObject *o : objs )
  {
    _objects[ o ] = o;   // implicit conversion VObject* -> Observable*
    o->addObserver( this );
  }
  string title = objs.empty() ? string() : ( *objs.begin() )->name();
  if( objs.size() > 1 )
    title += ", ...";
  setWindowTitle( tr( "Volume rendering: " ) + title.c_str() );

  QVBoxLayout *vl = new QVBoxLayout( this );
  QFormLayout *fl = new QFormLayout;
  vl->addLayout( fl );

  _mode = new QComboBox;
  _mode->addItem( tr( "Composite (transparency)" ), int( VObject::Composite ) );
  _mode->addItem( tr( "Maximum intensity projection (MIP)" ),
                  int( VObject::MIP ) );
  _mode->addItem( tr( "Sum (additive projection)" ), int( VObject::Sum ) );
  _mode->setToolTip(
    tr( "<p align=\"justify\"><b>Composite</b>: colors and opacities of "
        "the palette are accumulated along each ray.<br>"
        "<b>MIP</b>: each pixel shows the brightest value along its ray, "
        "through the palette.<br>"
        "<b>Sum</b>: the palette colors are added along each ray, like an "
        "X-ray; bright or thick structures saturate to the palette's top "
        "color.</p>" ) );
  fl->addRow( tr( "Rendering mode:" ), _mode );

  _step = new QDoubleSpinBox;
  _step->setRange( 0.05, 4. );
  _step->setSingleStep( 0.05 );
  _step->setDecimals( 2 );
  _step->setSuffix( tr( " voxel" ) );
  _step->setToolTip(
    tr( "<p align=\"justify\">Distance between two samples along a ray, "
        "in voxels. Smaller: finer details, slower rendering. Opacities "
        "are corrected for the step.</p>" ) );
  fl->addRow( tr( "Sampling step:" ), _step );

  // opacity: slider + spin box, kept in sync
  QWidget *ow = new QWidget;
  QHBoxLayout *ol = new QHBoxLayout( ow );
  ol->setContentsMargins( 0, 0, 0, 0 );
  _opacitySlider = new QSlider( Qt::Horizontal );
  _opacitySlider->setRange( 0, 200 );
  _opacity = new QDoubleSpinBox;
  _opacity->setRange( 0., 2. );
  _opacity->setSingleStep( 0.05 );
  _opacity->setDecimals( 2 );
  ol->addWidget( _opacitySlider, 1 );
  ol->addWidget( _opacity );
  ow->setToolTip(
    tr( "<p align=\"justify\">Factor applied to the opacity of the "
        "palette: below 1 the volume is more transparent, above 1 more "
        "opaque. The palette itself is not changed.</p>" ) );
  fl->addRow( tr( "Opacity:" ), ow );

  // lighting: on/off + strength
  QWidget *lw = new QWidget;
  QHBoxLayout *ll = new QHBoxLayout( lw );
  ll->setContentsMargins( 0, 0, 0, 0 );
  _shading = new QCheckBox( tr( "on" ) );
  _shadingStrength = new QDoubleSpinBox;
  _shadingStrength->setRange( 0., 1. );
  _shadingStrength->setSingleStep( 0.05 );
  _shadingStrength->setDecimals( 2 );
  _shadingStrength->setPrefix( tr( "strength " ) );
  ll->addWidget( _shading );
  ll->addWidget( _shadingStrength, 1 );
  lw->setToolTip(
    tr( "<p align=\"justify\">Shades the volume with the window light, "
        "using the density gradient as surface normal: gives relief to "
        "structures. Composite mode only. Slower.</p>" ) );
  fl->addRow( tr( "Lighting:" ), lw );

  _interpolation = new QComboBox;
  _interpolation->addItem( tr( "Linear (smooth)" ), int( VObject::Linear ) );
  _interpolation->addItem( tr( "Nearest voxel (labels)" ),
                           int( VObject::Nearest ) );
  _interpolation->setToolTip(
    tr( "<p align=\"justify\"><b>Linear</b>: values are interpolated "
        "between voxels, for continuous images.<br>"
        "<b>Nearest voxel</b>: exact voxel values and palette colors, for "
        "label or segmentation volumes (linear interpolation would create "
        "intermediate labels at boundaries).</p>" ) );
  fl->addRow( tr( "Interpolation:" ), _interpolation );
  vl->addStretch( 1 );

  updateControls();

  connect( _mode, QOverload<int>::of( &QComboBox::currentIndexChanged ),
           this, [ this ]( int index )
           {
             if( _operating || index < 0 )
               return;
             VObject::RenderMode m
               = VObject::RenderMode( _mode->itemData( index ).toInt() );
             apply( [ m ]( VObject *o ) { o->setRenderMode( m ); } );
             updateControls();   // lighting: composite mode only
           } );
  connect( _step, QOverload<double>::of( &QDoubleSpinBox::valueChanged ),
           this, [ this ]( double v )
           {
             if( _operating )
               return;
             apply( [ v ]( VObject *o ) { o->setSamplingStep( float( v ) ); } );
           } );
  // the slider only drives the spin box, which applies the value
  connect( _opacitySlider, &QSlider::valueChanged, this, [ this ]( int i )
           {
             if( !_operating )
               _opacity->setValue( i / 100. );
           } );
  connect( _opacity, QOverload<double>::of( &QDoubleSpinBox::valueChanged ),
           this, [ this ]( double v )
           {
             if( _operating )
               return;
             _operating = true;   // no loop back from the slider
             _opacitySlider->setValue( int( std::lround( v * 100. ) ) );
             _operating = false;
             apply( [ v ]( VObject *o ) { o->setOpacityScale( float( v ) ); } );
           } );
  connect( _shading, &QCheckBox::toggled, this, [ this ]( bool on )
           {
             if( _operating )
               return;
             _shadingStrength->setEnabled( on );
             apply( [ on ]( VObject *o ) { o->setShading( on ); } );
           } );
  connect( _shadingStrength,
           QOverload<double>::of( &QDoubleSpinBox::valueChanged ),
           this, [ this ]( double v )
           {
             if( _operating )
               return;
             apply( [ v ]( VObject *o )
                    { o->setShadingStrength( float( v ) ); } );
           } );
  connect( _interpolation,
           QOverload<int>::of( &QComboBox::currentIndexChanged ),
           this, [ this ]( int index )
           {
             if( _operating || index < 0 )
               return;
             VObject::Interpolation m = VObject::Interpolation(
               _interpolation->itemData( index ).toInt() );
             apply( [ m ]( VObject *o ) { o->setInterpolation( m ); } );
           } );
}


VolumeRenderingWindow::~VolumeRenderingWindow()
{
  // cleanupObserver() may call unregisterObservable(): no deleteLater()
  // on a window already being destroyed
  _destroying = true;
  cleanupObserver();
}


void VolumeRenderingWindow::update( const Observable *, void *arg )
{
  if( arg != this )   // changed elsewhere (another window, a script)
    updateControls();
}


void VolumeRenderingWindow::unregisterObservable( Observable *observable )
{
  Observer::unregisterObservable( observable );
  _objects.erase( observable );
  if( _destroying )
    return;
  if( _objects.empty() )
    deleteLater();   // not "delete this": we are inside a notification
  else
    updateControls();
}


void VolumeRenderingWindow::updateControls()
{
  if( _objects.empty() )
    return;
  VObject *o = _objects.begin()->second;
  _operating = true;
  int i = _mode->findData( int( o->renderMode() ) );
  _mode->setCurrentIndex( i < 0 ? 0 : i );
  _step->setValue( o->samplingStep() );
  _opacity->setValue( o->opacityScale() );
  _opacitySlider->setValue( int( std::lround( o->opacityScale() * 100. ) ) );
  _shading->setChecked( o->shading() );
  _shadingStrength->setValue( o->shadingStrength() );
  i = _interpolation->findData( int( o->interpolation() ) );
  _interpolation->setCurrentIndex( i < 0 ? 0 : i );

  // lighting only applies to the composite mode
  bool composite = o->renderMode() == VObject::Composite;
  _shading->setEnabled( composite );
  _shadingStrength->setEnabled( composite && o->shading() );
  _operating = false;
}


void VolumeRenderingWindow::apply(
  const std::function<void( VObject * )> & change )
{
  for( auto & e : _objects )
  {
    change( e.second );
    // "this": our own update() ignores it; the windows redraw
    e.second->notifyObservers( this );
  }
}
