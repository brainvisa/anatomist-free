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
 */

#include <anatomist/color/shaderParameterWidgets.h>
#include <anatomist/surface/IShaderModule.h>
#include <anatomist/dialogs/colorDialog.h>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QPixmap>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>
#include <memory>

using namespace anatomist;
using namespace std;

/* Qt notes:
   - connect( sender, &Class::signal, context, lambda ) calls the lambda on
     each signal; the connection goes away with the context object. Here the
     context is the control itself.
   - setValue(), setChecked()... emit their signals too: values are set
     BEFORE connecting, so that building a control reports nothing. */

QWidget* shaderwidgets::parameterControl( const ShaderParameter & p,
                                          const vector<float> & current,
                                          ValueChanged changed,
                                          QWidget* dialogParent )
{
  unsigned n = ShaderParameter::components( p.type );
  vector<float> value = current;
  value.resize( n, 0.f );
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
      QObject::connect( cb, &QCheckBox::toggled, cb,
                        [ changed ]( bool on )
                        { changed( { on ? 1.f : 0.f } ); } );
      return cb;
    }

    case ShaderParameter::Int:
    {
      QSpinBox *sb = new QSpinBox;
      sb->setRange( (int) minimum, (int) maximum );
      sb->setValue( (int) value[0] );
      QObject::connect( sb, QOverload<int>::of( &QSpinBox::valueChanged ), sb,
                        [ changed ]( int v ) { changed( { (float) v } ); } );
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

      // moving the slider sets the spin box, which reports the value
      QObject::connect( slider, &QSlider::valueChanged, sb,
                        [ sb, minimum, maximum ]( int i )
                        {
                          sb->setValue( minimum
                                        + ( maximum - minimum ) * i / 1000. );
                        } );
      QObject::connect(
        sb, QOverload<double>::of( &QDoubleSpinBox::valueChanged ), sb,
        [ changed, slider, minimum, maximum ]( double v )
        {
          // update the slider without looping back into the spin box
          slider->blockSignals( true );
          slider->setValue( (int) std::lround(
            ( v - minimum ) / ( maximum - minimum ) * 1000. ) );
          slider->blockSignals( false );
          changed( { (float) v } );
        } );
      return w;
    }

    case ShaderParameter::Color:
    {
      QPushButton *button = new QPushButton;
      button->setMaximumWidth( 48 );
      // the color shown by the button, updated on each choice
      shared_ptr<vector<float> > shown( new vector<float>( value ) );
      shown->resize( 4, 1.f );
      auto setIcon = [ button ]( const vector<float> & c )
      {
        QPixmap pix( 32, 16 );
        pix.fill( QColor::fromRgbF( c[0], c[1], c[2] ) );
        button->setIcon( pix );
      };
      setIcon( *shown );
      string title = p.label.empty() ? p.name : p.label;
      QObject::connect(
        button, &QPushButton::clicked, button,
        [ changed, shown, setIcon, dialogParent, title ]()
        {
          vector<float> & c = *shown;
          int alpha = (int) ( c[3] * 255.9 );
          QColor col = QAColorDialog::getColor(
            QColor::fromRgbF( c[0], c[1], c[2] ), dialogParent,
            title.c_str(), &alpha, 0 );
          if( !col.isValid() )
            return;
          c = { (float) col.redF(), (float) col.greenF(),
                (float) col.blueF(), alpha / 255.f };
          setIcon( c );
          changed( c );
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
        QObject::connect(
          sb, QOverload<double>::of( &QDoubleSpinBox::valueChanged ), sb,
          [ changed, boxes ]( double )
          {
            vector<float> v;
            for( QDoubleSpinBox *b : boxes )
              v.push_back( (float) b->value() );
            changed( v );
          } );
      return w;
    }
  }
  return nullptr;  // not reached: every type is handled above
}


bool shaderwidgets::addModuleSection( QVBoxLayout* layout,
                                      const string & module,
                                      const vector<ShaderParameter> & params,
                                      ValueGetter current,
                                      ParameterChanged changed,
                                      set<string> & expanded,
                                      QWidget* dialogParent )
{
  if( params.empty() )
    return false;

  bool open = expanded.count( module ) != 0;

  QToolButton *header = new QToolButton;
  header->setText( QString::fromStdString( module ) );
  header->setToolButtonStyle( Qt::ToolButtonTextBesideIcon );
  header->setArrowType( open ? Qt::DownArrow : Qt::RightArrow );
  header->setAutoRaise( true );   // flat, like a title
  QFont font = header->font();
  font.setBold( true );
  header->setFont( font );
  layout->addWidget( header );

  QWidget *body = new QWidget;
  QFormLayout *fl = new QFormLayout( body );
  fl->setContentsMargins( 16, 0, 0, 4 );  // indented under the header
  for( const ShaderParameter & p : params )
  {
    string name = p.name;
    fl->addRow( QString::fromStdString( p.label.empty() ? p.name : p.label ),
                parameterControl( p, current( name ),
                                  [ changed, name ]( const vector<float> & v )
                                  { changed( name, v ); },
                                  dialogParent ) );
  }
  body->setVisible( open );
  layout->addWidget( body );

  set<string> *exp = &expanded;
  QObject::connect( header, &QToolButton::clicked, header,
                    [ exp, module, header, body ]()
                    {
                      bool show = !body->isVisible();
                      body->setVisible( show );
                      header->setArrowType( show ? Qt::DownArrow
                                                 : Qt::RightArrow );
                      if( show )
                        exp->insert( module );
                      else
                        exp->erase( module );
                    } );
  return true;
}
