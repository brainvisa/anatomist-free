#ifndef ANA_MOBJECT_VOLUMERENDERINGWINDOW_H
#define ANA_MOBJECT_VOLUMERENDERINGWINDOW_H

#include <anatomist/observer/Observer.h>
#include <QWidget>
#include <functional>
#include <map>
#include <set>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSlider;

namespace anatomist
{
  class VObject;

  /** Volume rendering properties window, opened from the VObject menu
      (Fusion > Volume rendering properties, see
      VObject::volumeRenderingProperties()).

      It edits the rendering options of one or several VObjects
      (rendering mode, sampling step, opacity, lighting, interpolation: see
      VObject), shows the
      values of the first one, follows changes made elsewhere (another
      window, a script), and closes when all its objects are deleted.
      It deletes itself when closed (Qt::WA_DeleteOnClose).
  */
  class VolumeRenderingWindow : public QWidget, public Observer
  {
  public:
    explicit VolumeRenderingWindow( const std::set<VObject *> & objects,
                                    QWidget *parent = nullptr );
    virtual ~VolumeRenderingWindow();

    /// An object changed: shows its values (unless the change came from here)
    virtual void update( const Observable *observable, void *arg );

  protected:
    /// An object is being deleted: forgets it, closes when none is left
    virtual void unregisterObservable( Observable *observable );

  private:
    /// sets the controls from the first object
    void updateControls();
    /// applies a change to every object, then redraws their windows
    void apply( const std::function<void( VObject * )> & change );

    /* VObjects by their Observable address, recorded while they are valid:
       unregisterObservable() is called during their destruction, when a
       cast from Observable* to VObject* would no longer be safe */
    std::map<Observable *, VObject *> _objects;
    QComboBox *_mode = nullptr;
    QDoubleSpinBox *_step = nullptr;
    QSlider *_opacitySlider = nullptr;   // 0..200 = opacity 0..2
    QDoubleSpinBox *_opacity = nullptr;
    QCheckBox *_shading = nullptr;
    QDoubleSpinBox *_shadingStrength = nullptr;
    QComboBox *_interpolation = nullptr;
    bool _operating = false;   // set while the code updates the controls
    bool _destroying = false;
  };
}

#endif
