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
 
#include <anatomist/color/wRendering.h>
 
#include <qlayout.h>
#include <qcheckbox.h>
#include <qlabel.h>
#include <qtabbar.h>
#include <qradiobutton.h>
#include <qpixmap.h>
#include <anatomist/application/Anatomist.h>
#include <anatomist/object/Object.h>
#include <anatomist/processor/Processor.h>
#include <anatomist/commands/cSetMaterial.h>
#include <anatomist/object/objectparamselect.h>
#include <anatomist/application/settings.h>
#include <anatomist/dialogs/colorDialog.h>
#include <cartobase/object/object.h>
#include <anatomist/commands/cSetShader.h>
#include <anatomist/surface/glcomponent.h>
#include <anatomist/surface/shaderModuleRegistry.h>
#include <QDoubleValidator>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <cmath>
#include <map>
 
using namespace anatomist;
using namespace std;
 
 
struct RenderingWindow::Private
{
  Private( const set<AObject *> & o ) : operating( false ), initial( o ), modified( false )
  {}
  bool			operating;
  set<AObject *>	initial;
  ObjectParamSelect	*objsel;
  bool			modified;

  // Shader tab
  QComboBox                    *illuminationCombo = nullptr;
  map<string, QCheckBox *>     effectBoxes;   // effect module name -> box
  QVBoxLayout                  *paramsLayout = nullptr;
  QWidget                      *paramsWidget = nullptr; // rebuilt on change
  set<string>                  expandedModules; // open parameter sections
  set<string>                  listedModules; // modules shown in the lists
  QVBoxLayout                  *effectsLayout = nullptr;
  QWidget                      *effectsWidget = nullptr; // rebuilt on change
  int                          registryListener = -1;
  bool                         shaderModified = false;
};
 
 
//	Real RenderingWindow class
 
 
RenderingWindow::RenderingWindow( const set<AObject *> &objL, QWidget* parent,
                                  const char *name, Qt::WindowFlags f )
  : QWidget( parent, f ), _parents( objL ), 
    _privdata( new Private( objL ) )
{
 
  setObjectName(name);
  setAttribute(Qt::WA_DeleteOnClose);
  setupUi(this);
 
  if( _parents.size() > 0 )
    _material = (*_parents.begin())->GetMaterial();
 
  for (set<AObject *>::iterator it=_parents.begin();
       it!=_parents.end();++it)
    (*it)->addObserver( (Observer*)this );
 
  setWindowTitle( name );
  if( windowFlags() & Qt::Window )
  {
    QPixmap anaicon( Settings::findResourceFile( "icons/icon.xpm"
      ).c_str() );
    if( !anaicon.isNull() )
      setWindowIcon( anaicon );
  }
 
 
  ObjectParamSelect *sel
    = new ObjectParamSelect( _parents, select_container_widget);
  _privdata->objsel = sel;
  QVBoxLayout	*vboxlayout = new QVBoxLayout(select_container_widget);
  vboxlayout->addWidget(sel);
  vboxlayout->setSpacing(0);
  select_container_widget->layout()->setContentsMargins( 0, 0, 0, 0 );
 
  lineWidth_lineEdit->setValidator( new QDoubleValidator( 0., 100., 2, 0 ) );
 
  // connections
  connect( sel, SIGNAL( selectionStarts() ), this, SLOT( chooseObject() ) );
  connect( sel, 
           SIGNAL( objectsSelected( const std::set<anatomist::AObject *> & ) ),
           this, 
           SLOT( objectsChosen( const std::set<anatomist::AObject *> & ) ) );
 
  connect( rendering_buttonGroup, SIGNAL( idClicked( int ) ), this,
           SLOT( renderModeChanged( int ) ) );
  connect( selection_buttonGroup, SIGNAL( idClicked( int ) ), this,
           SLOT( selectionModeChanged( int ) ) );
  connect( lineWidth_lineEdit, SIGNAL( editingFinished() ), this,
           SLOT( lineWidthChanged() ) );
  connect( display_buttonGroup, SIGNAL( idClicked( int) ), this,
           SLOT( renderPropertyChanged( int ) ) );
  connect( color_normals_checkBox, SIGNAL( stateChanged( int ) ), this,
           SLOT( colorNormalsChanged( int ) ) );
  connect( unlitColor_pushButton, SIGNAL( clicked() ), this,
           SLOT( unlitColorClicked() ) );
 
  buildShaderTab();
  // modules added, removed or reloaded while Anatomist runs (module files
  // edited on disk): rebuild the lists and the parameter controls
  _privdata->registryListener = ShaderModuleRegistry::addChangeListener(
    [ this ]()
    {
      fillModuleLists();
      updateInterface();
    } );

  updateInterface();
  static_cast<QBoxLayout *>( layout() )->addStretch( 1 );
 
}
 
 
RenderingWindow::~RenderingWindow()
{
  ShaderModuleRegistry::removeChangeListener( _privdata->registryListener );
  _privdata->operating = true;
 
  /* sending SetMaterial command only when window is closed, to avoid sending
     thousands of commands while tuning the colors */
  runCommand();
 
  cleanupObserver();
 
  delete _privdata;
}
 
 
void RenderingWindow::update( const Observable*, void* arg )
{
  if( arg != this && !_privdata->operating )
    updateInterface();
}
 
 
void RenderingWindow::unregisterObservable( Observable* obs )
{
  runCommand();
  Observer::unregisterObservable( obs );
  AObject	*o = dynamic_cast<AObject *>( obs );
  if( !o )
    return;
  _parents.erase( o );
  _privdata->objsel->updateLabel( _parents );
  updateInterface();
}
 
 
void RenderingWindow::updateObjectsRendering()
{
  set<AObject *>::const_iterator io, fo=objects().end();
 
  for( io=objects().begin(); io!=fo; ++io )
    (*io)->SetMaterial( getMaterial() );
  for( io=objects().begin(); io!=fo; ++io )
  {
    (*io)->notifyObservers( this );
    (*io)->clearHasChangedFlags();
  }
}
 
 
namespace
{
 
  void setButtonState( QAbstractButton* b, int x )
  {
    QCheckBox	*cb = dynamic_cast<QCheckBox *>( b );
    if( !cb )
      return;
    if( x > 1 )
      x = 1;
    switch( x )
      {
      case 0:
        cb->setCheckState( Qt::Unchecked );
        break;
      case 1:
        cb->setCheckState( Qt::Checked );
        break;
      default:
        cb->setCheckState( Qt::PartiallyChecked );
      }
  }
 
}
 
void RenderingWindow::updateInterface()
{
  if( _privdata->operating )
    return;
 
  _privdata->operating = true;
 
  blockSignals( true );
 
  if( _parents.empty() )
  {
    tabWidget->setEnabled( false );
  }
  else
  {
    tabWidget->setEnabled( true );
 
    //material
    _material = (*_parents.begin())->GetMaterial();
    rendering_buttonGroup->button(
      -_material.renderProperty(Material::RenderMode) - 3)->setChecked(true);
    int selmode = _material.renderProperty( Material::SelectableMode );
    if( selmode < 0 )
      selmode = Material::SelectableWhenOpaque;
    selection_buttonGroup->button( -selmode - 2 )->setChecked(true);
    setButtonState(lighting_checkBox,
                   _material.renderProperty(Material::RenderLighting));
    setButtonState(smooth_shading_checkBox,
                   _material.renderProperty(Material::RenderSmoothShading));
    setButtonState(smooth_polygons_checkBox,
                   _material.renderProperty(Material::RenderFiltering));
    setButtonState(depth_buffer_checkBox,
                   _material.renderProperty(Material::RenderZBuffer));
    setButtonState(cull_polygon_faces_checkBox,
                   _material.renderProperty(Material::RenderFaceCulling));
    int ff = -1;
    if( _material.renderProperty(Material::FrontFace) >= 0 )
      ff = 1 - _material.renderProperty(Material::FrontFace);
    setButtonState( frontface_checkBox, ff );
    color_normals_checkBox->setChecked(
      _material.renderProperty( Material::ShaderColorNormals ) > 0 );
    lineWidth_lineEdit->setText( QString::number( _material.lineWidth() ) );
    QPixmap pix( 32, 16 );
    pix.fill( QColor( (int) ( _material.unlitColor(0) * 255.9 ),
                      (int) ( _material.unlitColor(1) * 255.9 ),
                      (int) ( _material.unlitColor(2) * 255.9 ) ) );
    unlitColor_pushButton->setIcon( pix );

    updateShaderTab();
  }
 
  blockSignals( false );
  _privdata->operating = false;
}
 
 
void RenderingWindow::chooseObject()
{
  set<AObject *>::iterator	ir = _privdata->initial.begin(), 
    er = _privdata->initial.end(), ir2;
  while( ir!=er )
    if( theAnatomist->hasObject( *ir ) )
      ++ir;
    else
      {
        ir2 = ir;
        ++ir;
        _privdata->initial.erase( ir2 );
      }
 
  _privdata->objsel->selectObjects( _privdata->initial, _parents );
}
 
 
void RenderingWindow::objectsChosen( const set<AObject *> & o )
{
  _privdata->operating = true;
  runCommand();
 
  set<AObject *>::const_iterator	i, e = o.end();
  while( !_parents.empty() )
    (*_parents.begin())->deleteObserver( this );
  _parents = o;
  for( i=o.begin(); i!=e; ++i )
    (*i)->addObserver( this );
 
  _privdata->objsel->updateLabel( o );
  _privdata->operating = false;
  updateInterface();
}
 
 
void RenderingWindow::runCommand()
{
  if( _privdata->modified && !_parents.empty() )
    {
      string	rmode, smode;
 
      switch( _material.renderProperty( Material::RenderMode ) )
      {
      case Material::Normal:
        rmode = "normal";
        break;
      case Material::Wireframe:
        rmode = "wireframe";
        break;
      case Material::Outlined:
        rmode = "outlined";
        break;
      case Material::HiddenWireframe:
        rmode = "hiddenface_wireframe";
        break;
      default:
        rmode = "default";
      }
      vector<float> unlit(4);
      unlit[0] = _material.unlitColor(0);
      unlit[1] = _material.unlitColor(1);
      unlit[2] = _material.unlitColor(2);
      unlit[3] = _material.unlitColor(3);
      switch( _material.renderProperty( Material::SelectableMode ) )
      {
      case Material::AlwaysSelectable:
        smode = "always_selectable";
        break;
      case Material::GhostSelection:
        smode = "ghost";
        break;
      case Material::SelectableWhenOpaque:
        smode = "selectable_when_opaque";
        break;
      case Material::SelectableWhenNotTotallyTransparent:
        smode = "selectable_when_not_totally_transparent";
        break;
      default:
        smode = "default";
        break;
      }
 
      SetMaterialCommand	*com 
        = new SetMaterialCommand
        ( _parents, _material.Ambient(), _material.Diffuse(), 
          _material.Emission(), _material.Specular(), _material.Shininess(), 
          true, _material.renderProperty( Material::RenderLighting ), 
          _material.renderProperty( Material::RenderSmoothShading ), 
          _material.renderProperty( Material::RenderFiltering ), 
          _material.renderProperty( Material::RenderZBuffer ), 
          _material.renderProperty( Material::RenderFaceCulling ), 
          rmode,
          _material.renderProperty( Material::FrontFace ),
          _material.lineWidth(),
          unlit,
          smode,
          -2, // use_shader: obsolete, left untouched
          _material.renderProperty( Material::ShaderColorNormals )
        );
      theProcessor->execute( com );
      _privdata->modified = false;
    }

  /* shader changes are already applied to the objects; the command records
     the final state of each object, for the history and scripts */
  if( _privdata->shaderModified && !_parents.empty() )
  {
    for( AObject *o : _parents )
    {
      GLComponent *glc = o->glAPI();
      if( !glc )
        continue;
      const set<string> & mods = glc->shaderModules();
      SetShaderCommand *com = new SetShaderCommand(
        set<AObject *>{ o }, vector<string>( mods.begin(), mods.end() ), true,
        vector<string>(), vector<string>(), glc->shaderParameters() );
      theProcessor->execute( com );
    }
    _privdata->shaderModified = false;
  }
}
 
 
void RenderingWindow::renderModeChanged( int x )
{
  if( _privdata->operating )
    return;
  _privdata->operating = true;
 
  _material.setRenderProperty( Material::RenderMode, -x - 3 );
 
  _privdata->modified = true;
  updateObjectsRendering();
  _privdata->operating = false;
}
 
 
void RenderingWindow::renderPropertyChanged( int x )
{
  if( _privdata->operating )
    return;
  _privdata->operating = true;
 
  int	y;
  switch(( (QCheckBox *) display_buttonGroup->button(x))->checkState() )
    {
    case Qt::Checked:
      y = 1;
      break;
    case Qt::Unchecked:
      y = 0;
      break;
    default:
      y = -1;
    }
 
  Material::RenderProperty prop = (Material::RenderProperty) (-x - 2);
  if( prop == Material::FrontFace && y >= 0 )
  {
    // front face 0 is CW: invert selection
    y = 1 - y;
  }
  _material.setRenderProperty( prop, y );
 
  _privdata->modified = true;
  updateObjectsRendering();
  _privdata->operating = false;
}
 
 
void RenderingWindow::colorNormalsChanged( int state )
{
  /* blockSignals( true ) in updateInterface() only blocks the signals of the
     window itself, not those of its child widgets: setChecked() on the
     checkbox still emits stateChanged(), hence this guard. */
  if( _privdata->operating )
    return;
  _privdata->operating = true;
 
  _material.setRenderProperty( Material::ShaderColorNormals,
                               state == Qt::Checked ? 1 : 0 );
 
  _privdata->modified = true;
  updateObjectsRendering();
  _privdata->operating = false;
}
 
 
void RenderingWindow::selectionModeChanged( int x )
{
  if( _privdata->operating )
    return;
  _privdata->operating = true;
 
  _material.setRenderProperty( Material::SelectableMode, -x - 2 );
 
  _privdata->modified = true;
  updateObjectsRendering();
  _privdata->operating = false;
}
 
 
void RenderingWindow::lineWidthChanged()
{
  if( _privdata->operating )
    return;
  _privdata->operating = true;
 
  bool ok = false;
  float value = lineWidth_lineEdit->text().toFloat( &ok );
  if( ok )
    _material.setLineWidth( value );
  else
    lineWidth_lineEdit->setText( QString::number( _material.lineWidth() ) );
 
  _privdata->modified = true;
  updateObjectsRendering();
  _privdata->operating = false;
}
 
 
void RenderingWindow::unlitColorClicked()
{
  if( _privdata->operating )
    return;
  _privdata->operating = true;
 
  const GLfloat* mcol = _material.unlitColor();
  int   alpha = (int) ( mcol[3] * 255.9 );
 
  QColor col
    = QAColorDialog::getColor(
      QColor( (int) ( mcol[0] * 255.9 ),
              (int) ( mcol[1] * 255.9 ),
              (int) ( mcol[2] * 255.9 ) ),
      this,
      tr( "Unlit color" ).toStdString().c_str(), &alpha, 0 );
  if( col.isValid() )
  {
    _material.setUnlitColor( ((float) col.red()) / 255,
                             ((float) col.green()) / 255,
                             ((float) col.blue()) / 255,
                             ((float) alpha) / 255 );
 
    QPixmap pix( 32, 16 );
    pix.fill( col );
    unlitColor_pushButton->setIcon( pix );
  }
 
  _privdata->modified = true;
  updateObjectsRendering();
  _privdata->operating = false;
}

// ---------------------------------------------------------------------------
// Shader tab
// ---------------------------------------------------------------------------

/* The Shader tab is built in code rather than in color_rendering.ui, since
   its contents depend on the shader modules registered at run time (by
   Anatomist and by plugins).

   Qt notes:
   - a widget created with "new" and added to a layout becomes a child of the
     widget that owns the layout: Qt deletes it with its parent, so there is
     no delete to write (except to rebuild the parameters, below);
   - connect( sender, &Class::signal, this, [ ... ]( args ){ ... } ) calls the
     lambda each time the signal is emitted. The 3rd argument ("this") is the
     context: the connection is removed when this window is destroyed;
   - some signals exist in several versions (e.g. QSpinBox::valueChanged(int)
     and valueChanged(const QString &) in Qt 5): QOverload<int>::of( ... )
     selects one;
   - setChecked(), setValue()... emit their signals too, even when called by
     the code: the handlers test _privdata->operating, set by
     updateInterface(), to ignore them (blockSignals() on the window does not
     block the signals of its child widgets). */

namespace
{
  /// Objects whose shaders the window edits (children included), with a GL API
  vector<AObject *> glTargets( const set<AObject *> & parents )
  {
    vector<AObject *> targets;
    for( AObject *o : SetShaderCommand::shaderTargets( parents ) )
      if( o->glAPI() )
        targets.push_back( o );
    return targets;
  }

  /** Modules the Shader tab offers for these objects: illumination models
      and per-object effects (not window-only ones) compatible with at
      least one of them. With no object, all of them (the tab is disabled
      anyway). */
  set<string> availableModules( const set<AObject *> & parents )
  {
    vector<AObject *> targets = glTargets( parents );
    set<string> names;
    for( ShaderKind kind : { ShaderKind::Illumination, ShaderKind::Effect } )
    {
      vector<string> kindNames = targets.empty()
        ? ShaderModuleRegistry::moduleNames( kind )
        : ShaderModuleRegistry::compatibleModuleNames( kind, targets );
      for( const string & n : kindNames )
      {
        carto::rc_ptr<IShaderModule> m = ShaderModuleRegistry::module( n );
        if( !m.isNull() && !m->windowOnly() )
          names.insert( n );
      }
    }
    return names;
  }
}


void RenderingWindow::buildShaderTab()
{
  QWidget *tab = new QWidget;
  QVBoxLayout *vl = new QVBoxLayout( tab );

  // illumination model: one at most
  QHBoxLayout *hl = new QHBoxLayout;
  hl->addWidget( new QLabel( tr( "Illumination model:" ) ) );
  QComboBox *combo = new QComboBox;
  hl->addWidget( combo, 1 );
  vl->addLayout( hl );
  _privdata->illuminationCombo = combo;

  connect( combo, QOverload<int>::of( &QComboBox::currentIndexChanged ),
           this, [ this, combo ]( int index )
           {
             if( _privdata->operating || index < 0 )
               return;
             setIlluminationModel(
               combo->itemData( index ).toString().toStdString() );
           } );

  // effects: any number
  QGroupBox *effects = new QGroupBox( tr( "Effects" ) );
  _privdata->effectsLayout = new QVBoxLayout( effects );
  vl->addWidget( effects );

  // parameters of the active modules, rebuilt when modules change
  QGroupBox *params = new QGroupBox( tr( "Parameters" ) );
  _privdata->paramsLayout = new QVBoxLayout( params );
  vl->addWidget( params );
  vl->addStretch( 1 );

  fillModuleLists();

  tabWidget->addTab( tab, tr( "Shader" ) );
}


void RenderingWindow::fillModuleLists()
{
  // programmatic changes below must not be taken as user actions
  bool wasOperating = _privdata->operating;
  _privdata->operating = true;

  /* only the modules compatible with the selected objects (see
     ShaderModuleRegistry::isCompatible()); updateShaderTab() calls this
     again when the selection changes that list */
  set<string> available = availableModules( _parents );
  _privdata->listedModules = available;

  // illumination models
  QComboBox *combo = _privdata->illuminationCombo;
  combo->clear();
  combo->addItem( tr( "None" ), QString() );  // item data: module name
  for( const string & n
         : ShaderModuleRegistry::moduleNames( ShaderKind::Illumination ) )
    if( available.count( n ) )
      combo->addItem( QString::fromStdString( n ),
                      QString::fromStdString( n ) );

  // effects. Window-only effects (fog, depth peeling) are switched on in the
  // window (Scene tools), not per object: not listed (availableModules()).
  delete _privdata->effectsWidget;  // deletes the previous check boxes
  _privdata->effectBoxes.clear();
  QWidget *w = new QWidget;
  QVBoxLayout *el = new QVBoxLayout( w );
  el->setContentsMargins( 0, 0, 0, 0 );
  for( const string & n
         : ShaderModuleRegistry::moduleNames( ShaderKind::Effect ) )
  {
    if( !available.count( n ) )
      continue;
    QCheckBox *cb = new QCheckBox( QString::fromStdString( n ) );
    el->addWidget( cb );
    _privdata->effectBoxes[ n ] = cb;
    connect( cb, &QCheckBox::toggled, this, [ this, n ]( bool on )
             {
               if( _privdata->operating )
                 return;
               setEffectEnabled( n, on );
             } );
  }
  if( _privdata->effectBoxes.empty() )
    el->addWidget( new QLabel( tr( "No effect available" ) ) );
  _privdata->effectsWidget = w;
  _privdata->effectsLayout->addWidget( w );

  _privdata->operating = wasOperating;
}


GLComponent* RenderingWindow::firstGLComponent() const
{
  // a selected object first, else one of their children (an MObject may
  // have no GL API of its own)
  for( AObject *o : _parents )
    if( o->glAPI() )
      return o->glAPI();
  for( AObject *o : SetShaderCommand::shaderTargets( _parents ) )
    if( o->glAPI() )
      return o->glAPI();
  return nullptr;
}


void RenderingWindow::updateShaderTab()
{
  // called by updateInterface(), with _privdata->operating set

  // other objects selected: the compatible modules may differ. The lists
  // are rebuilt only then, not at every update of the objects.
  if( availableModules( _parents ) != _privdata->listedModules )
    fillModuleLists();

  GLComponent *glc = firstGLComponent();
  _privdata->illuminationCombo->setEnabled( glc != nullptr );
  for( auto & e : _privdata->effectBoxes )
    e.second->setEnabled( glc != nullptr );

  if( glc )
  {
    const set<string> & mods = glc->shaderModules();

    int index = 0;  // "None"
    QComboBox *combo = _privdata->illuminationCombo;
    for( int i = 1; i < combo->count(); ++i )
      if( mods.count( combo->itemData( i ).toString().toStdString() ) )
        index = i;
    combo->setCurrentIndex( index );

    for( auto & e : _privdata->effectBoxes )
      e.second->setChecked( mods.count( e.first ) != 0 );
  }

  buildParameterControls();
}


void RenderingWindow::buildParameterControls()
{
  // deleting the widget deletes all the controls it contains
  delete _privdata->paramsWidget;
  QWidget *w = new QWidget;
  QVBoxLayout *vl = new QVBoxLayout( w );
  vl->setContentsMargins( 0, 0, 0, 0 );
  vl->setSpacing( 2 );
  _privdata->paramsWidget = w;
  _privdata->paramsLayout->addWidget( w );

  GLComponent *glc = firstGLComponent();
  bool any = false;
  if( glc )
    for( const string & name : glc->shaderModules() )
    {
      carto::rc_ptr<IShaderModule> m = ShaderModuleRegistry::module( name );
      if( m.isNull() )
        continue;
      vector<ShaderParameter> params = m->parameters();
      if( params.empty() )
        continue;
      any = true;

      /* one collapsible section per module: a header button with an arrow,
         which shows or hides the body holding the parameter controls. The
         open sections are remembered in _privdata->expandedModules, since
         this panel is rebuilt each time a module is added or removed. */
      bool open = _privdata->expandedModules.count( name ) != 0;

      QToolButton *header = new QToolButton;
      header->setText( QString::fromStdString( name ) );
      header->setToolButtonStyle( Qt::ToolButtonTextBesideIcon );
      header->setArrowType( open ? Qt::DownArrow : Qt::RightArrow );
      header->setAutoRaise( true );   // flat, like a title
      QFont font = header->font();
      font.setBold( true );
      header->setFont( font );
      vl->addWidget( header );

      QWidget *body = new QWidget;
      QFormLayout *fl = new QFormLayout( body );
      fl->setContentsMargins( 16, 0, 0, 4 );  // indented under the header
      for( const ShaderParameter & p : params )
        fl->addRow( QString::fromStdString( p.label.empty() ? p.name
                                                            : p.label ),
                    parameterControl( name, p,
                                      glc->shaderParameter( name, p.name ) ) );
      body->setVisible( open );
      vl->addWidget( body );

      connect( header, &QToolButton::clicked, this,
               [ this, name, header, body ]()
               {
                 bool show = !body->isVisible();
                 body->setVisible( show );
                 header->setArrowType( show ? Qt::DownArrow
                                            : Qt::RightArrow );
                 if( show )
                   _privdata->expandedModules.insert( name );
                 else
                   _privdata->expandedModules.erase( name );
               } );
    }

  if( !any )
    vl->addWidget( new QLabel( tr( "No parameter" ) ) );
}


QWidget* RenderingWindow::parameterControl( const string & module,
                                            const ShaderParameter & p,
                                            const vector<float> & current )
{
  unsigned n = ShaderParameter::components( p.type );
  vector<float> value = current;
  value.resize( n, 0.f );
  const string param = p.name;
  float minimum = p.minimum, maximum = p.maximum;
  if( maximum <= minimum )
  {
    minimum = -1e6f;
    maximum = 1e6f;
  }

  switch( p.type )
  {
    case ShaderParameter::Bool:
    {
      QCheckBox *cb = new QCheckBox;
      cb->setChecked( value[0] != 0.f );
      connect( cb, &QCheckBox::toggled, this,
               [ this, module, param ]( bool on )
               {
                 setParameterValue( module, param, { on ? 1.f : 0.f } );
               } );
      return cb;
    }

    case ShaderParameter::Int:
    {
      QSpinBox *sb = new QSpinBox;
      sb->setRange( (int) minimum, (int) maximum );
      sb->setValue( (int) value[0] );
      connect( sb, QOverload<int>::of( &QSpinBox::valueChanged ), this,
               [ this, module, param ]( int v )
               {
                 setParameterValue( module, param, { (float) v } );
               } );
      return sb;
    }

    case ShaderParameter::Float:
    {
      // slider (0 to 1000) + spin box, kept in sync
      QWidget *w = new QWidget;
      QHBoxLayout *hl = new QHBoxLayout( w );
      hl->setContentsMargins( 0, 0, 0, 0 );
      QSlider *slider = new QSlider( Qt::Horizontal );
      slider->setRange( 0, 1000 );
      QDoubleSpinBox *sb = new QDoubleSpinBox;
      sb->setDecimals( 3 );
      sb->setRange( minimum, maximum );
      sb->setSingleStep( ( maximum - minimum ) / 100. );
      sb->setValue( value[0] );
      slider->setValue( (int) std::lround( ( value[0] - minimum )
                                           / ( maximum - minimum ) * 1000. ) );
      hl->addWidget( slider, 1 );
      hl->addWidget( sb );

      // moving the slider sets the spin box, which applies the value
      connect( slider, &QSlider::valueChanged, this,
               [ sb, minimum, maximum ]( int i )
               {
                 sb->setValue( minimum + ( maximum - minimum ) * i / 1000. );
               } );
      connect( sb, QOverload<double>::of( &QDoubleSpinBox::valueChanged ),
               this,
               [ this, module, param, slider, minimum, maximum ]( double v )
               {
                 // update the slider without looping back into the spin box
                 slider->blockSignals( true );
                 slider->setValue( (int) std::lround(
                   ( v - minimum ) / ( maximum - minimum ) * 1000. ) );
                 slider->blockSignals( false );
                 setParameterValue( module, param, { (float) v } );
               } );
      return w;
    }

    case ShaderParameter::Color:
    {
      QPushButton *button = new QPushButton;
      button->setMaximumWidth( 48 );
      auto setIcon = [ button ]( const vector<float> & c )
      {
        QPixmap pix( 32, 16 );
        pix.fill( QColor::fromRgbF( c[0], c[1], c[2] ) );
        button->setIcon( pix );
      };
      setIcon( value );
      connect( button, &QPushButton::clicked, this,
               [ this, module, param, button, setIcon ]()
               {
                 GLComponent *glc = firstGLComponent();
                 if( !glc )
                   return;
                 vector<float> c = glc->shaderParameter( module, param );
                 c.resize( 4, 1.f );
                 int alpha = (int) ( c[3] * 255.9 );
                 QColor col = QAColorDialog::getColor(
                   QColor::fromRgbF( c[0], c[1], c[2] ), this,
                   param.c_str(), &alpha, 0 );
                 if( !col.isValid() )
                   return;
                 vector<float> v = { (float) col.redF(), (float) col.greenF(),
                                     (float) col.blueF(), alpha / 255.f };
                 setIcon( v );
                 setParameterValue( module, param, v );
               } );
      return button;
    }

    default:  // Vec2, Vec3, Vec4: one spin box per component
    {
      QWidget *w = new QWidget;
      QHBoxLayout *hl = new QHBoxLayout( w );
      hl->setContentsMargins( 0, 0, 0, 0 );
      vector<QDoubleSpinBox *> boxes;
      for( unsigned i = 0; i < n; ++i )
      {
        QDoubleSpinBox *sb = new QDoubleSpinBox;
        sb->setDecimals( 3 );
        sb->setRange( minimum, maximum );
        sb->setSingleStep( ( maximum - minimum ) / 100. );
        sb->setValue( value[i] );
        hl->addWidget( sb );
        boxes.push_back( sb );
      }
      for( QDoubleSpinBox *sb : boxes )
        connect( sb, QOverload<double>::of( &QDoubleSpinBox::valueChanged ),
                 this, [ this, module, param, boxes ]( double )
                 {
                   vector<float> v;
                   for( QDoubleSpinBox *b : boxes )
                     v.push_back( (float) b->value() );
                   setParameterValue( module, param, v );
                 } );
      return w;
    }
  }
  return nullptr;  // not reached: every type is handled above
}


void RenderingWindow::setIlluminationModel( const string & name )
{
  for( AObject *o : SetShaderCommand::shaderTargets( _parents ) )
  {
    GLComponent *glc = o->glAPI();
    if( !glc )
      continue;
    // an object the model does not fit keeps its current one (in a mixed
    // selection, the list shows models that fit at least one object)
    if( !name.empty() && !ShaderModuleRegistry::isCompatible( name, *o ) )
      continue;
    // at most one illumination model: remove the current one(s)
    set<string> mods = glc->shaderModules();
    for( auto it = mods.begin(); it != mods.end(); )
    {
      carto::rc_ptr<IShaderModule> m = ShaderModuleRegistry::module( *it );
      if( !m.isNull() && m->kind() == ShaderKind::Illumination )
        it = mods.erase( it );
      else
        ++it;
    }
    if( !name.empty() )
      mods.insert( name );
    glc->setShaderModules( mods );
  }
  if( !name.empty() )
    _privdata->expandedModules.insert( name );  // show its parameters
  notifyShaderChange();
  buildParameterControls();
}


void RenderingWindow::setEffectEnabled( const string & name, bool enabled )
{
  for( AObject *o : SetShaderCommand::shaderTargets( _parents ) )
  {
    GLComponent *glc = o->glAPI();
    if( !glc )
      continue;
    if( enabled )
    {
      // mixed selection: only the objects the effect fits get it
      if( ShaderModuleRegistry::isCompatible( name, *o ) )
        glc->addShaderModule( name );
    }
    else
      glc->removeShaderModule( name );
  }
  if( enabled )
    _privdata->expandedModules.insert( name );  // show its parameters
  notifyShaderChange();
  buildParameterControls();
}


void RenderingWindow::setParameterValue( const string & module,
                                         const string & param,
                                         const vector<float> & value )
{
  if( _privdata->operating )
    return;
  for( AObject *o : SetShaderCommand::shaderTargets( _parents ) )
    if( o->glAPI() )
      o->glAPI()->setShaderParameter( module, param, value );
  notifyShaderChange();
}


void RenderingWindow::notifyShaderChange()
{
  _privdata->operating = true;
  _privdata->shaderModified = true;
  // children too: each one is drawn with its own shader settings
  for( AObject *o : SetShaderCommand::shaderTargets( _parents ) )
  {
    o->setChanged();
    o->notifyObservers( this );  // "this": ignored by update() below
    o->clearHasChangedFlags();
  }
  _privdata->operating = false;
}
