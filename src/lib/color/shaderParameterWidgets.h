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

#ifndef ANA_COLOR_SHADERPARAMETERWIDGETS_H
#define ANA_COLOR_SHADERPARAMETERWIDGETS_H

#include <functional>
#include <set>
#include <string>
#include <vector>

class QWidget;
class QVBoxLayout;

namespace anatomist
{
  struct ShaderParameter;

  /** Controls for the parameters of shader modules (see ShaderParameter),
      shared by the Shader tab of the object Rendering window
      (RenderingWindow) and the one of the 3D window settings
      (Tools3DWindow). They only show values and report changes: where
      values are stored (an object GLComponent, a window GLWidgetManager) is
      up to the caller.
  */
  namespace shaderwidgets
  {
    /// Called with the new value of a parameter (one float per component)
    typedef std::function<void( const std::vector<float> & )> ValueChanged;

    /** Creates the control of one parameter: check box (bool), spin box
        (int), slider and spin box (float), color button (color), one spin
        box per component (vec2/3/4).
        \param value Current value (resized to the number of components).
        \param changed Called on each change made by the user.
        \param dialogParent Parent of the color dialog.
    */
    QWidget* parameterControl( const ShaderParameter & param,
                               const std::vector<float> & value,
                               ValueChanged changed,
                               QWidget* dialogParent );

    /// Current value of a parameter of a module
    typedef std::function<std::vector<float>( const std::string & param )>
      ValueGetter;
    /// Called with a parameter name and its new value
    typedef std::function<void( const std::string & param,
                                const std::vector<float> & )>
      ParameterChanged;

    /** Adds to \p layout one collapsible section for a module: a bold
        header button with an arrow, and a body with one row per parameter.
        The section is open if \p expanded holds the module name; opening or
        closing it updates \p expanded (which must outlive the widgets), so
        that it stays open when the panel is rebuilt.
        Does nothing for a module without parameters.
        \return True if a section was added.
    */
    bool addModuleSection( QVBoxLayout* layout, const std::string & module,
                           const std::vector<ShaderParameter> & params,
                           ValueGetter current, ParameterChanged changed,
                           std::set<std::string> & expanded,
                           QWidget* dialogParent );
  }
}

#endif
