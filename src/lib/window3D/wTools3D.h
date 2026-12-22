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


#ifndef ANATOMIST_WINDOW3D_WTOOLS3D_H
#define ANATOMIST_WINDOW3D_WTOOLS3D_H

#include <anatomist/observer/Observer.h>
#include <qwidget.h>
#include <string>


class AWindow3D;

namespace anatomist
{
  class GLWidgetManager;
}


/**	Settings for 3D windows.

    Two tabs:
    - General: rendering mode, perspective, culling, clipping...
    - Shader: the window effects (shader modules applied to every object of
      the window: fog, depth peeling, plugin effects declared with
      scope=window), and their parameters. It is the window counterpart of
      the Shader tab of the object Rendering window.
*/
class Tools3DWindow : public QWidget, public anatomist::Observer
{
  Q_OBJECT

public:
  Tools3DWindow( AWindow3D *win );
  virtual ~Tools3DWindow();

  virtual void update( const anatomist::Observable* observable, void* arg );

public slots:
  void enableCube( bool state );
  void enableBoundingFrame( bool state );
  void setRenderMode( int modenum );
  void enablePerspective( bool );
  void setClipMode( int );
  void setClipDistance( int );
  void enableTransparentZ( bool );
  void setCulling( bool );
  void setFlatShading( bool );
  void setSmoothing( bool );
  void setFog( bool );
  void setPolygonsSorting( bool );
  void setCursorVisibility( int );

protected:
  AWindow3D	*_window;

  virtual void unregisterObservable( anatomist::Observable* );

protected slots:
  void enableDepthPeeling( bool );
  void setDepthPeelingPasses( int );
  void toggleSavingMode( int );

private:
  // Shader tab (window effects, see GLWidgetManager::windowShaderModules())
  /// creates the Shader tab
  QWidget* buildShaderTab();
  /// (re)creates the effect check boxes from the shader module registry
  void fillWindowEffects();
  /// sets the check boxes and the layer count from the window
  void updateShaderTab();
  /// (re)creates the parameter controls of the active window effects
  void buildParameterControls();
  /// switches a window effect on or off
  void setWindowEffect( const std::string & name, bool enabled );
  anatomist::GLWidgetManager* glManager() const;

  struct Private;
  Private	*d;
};


#endif
