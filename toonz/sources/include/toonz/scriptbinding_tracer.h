#pragma once

#ifndef SCRIPTBINDING_TRACER_H
#define SCRIPTBINDING_TRACER_H

#include "toonz/scriptbinding.h"

namespace TScriptBinding {

//! "Option 2" tone tracer: raster -> stacked tone layers of filled Bezier
//! shapes in a vector image (see toonzlib/beziertracer.h).
class DVAPI BezierTracer final : public Wrapper {
  Q_OBJECT
  QScriptValue m_info;
  QString m_svg;

public:
  BezierTracer();
  ~BezierTracer();

  WRAPPER_STD_METHODS(BezierTracer)
  Q_INVOKABLE QScriptValue toString();

  // parameters (also accepted as an options object by trace())
  Q_PROPERTY(int k READ getK WRITE setK)
  int getK() const { return m_k; }
  void setK(int v) { m_k = v; }
  Q_PROPERTY(double alphamax READ getAlphamax WRITE setAlphamax)
  double getAlphamax() const { return m_alphamax; }
  void setAlphamax(double v) { m_alphamax = v; }
  Q_PROPERTY(double smoothness READ getSmoothness WRITE setSmoothness)
  double getSmoothness() const { return m_smoothness; }
  void setSmoothness(double v) { m_smoothness = v; }
  Q_PROPERTY(double tolerance READ getTolerance WRITE setTolerance)
  double getTolerance() const { return m_tolerance; }
  void setTolerance(double v) { m_tolerance = v; }
  Q_PROPERTY(int turdsize READ getTurdsize WRITE setTurdsize)
  int getTurdsize() const { return m_turdsize; }
  void setTurdsize(int v) { m_turdsize = v; }
  Q_PROPERTY(double background READ getBackground WRITE setBackground)
  double getBackground() const { return m_background; }
  void setBackground(double v) { m_background = v; }
  Q_PROPERTY(double dpi READ getDpi WRITE setDpi)
  double getDpi() const { return m_dpi; }
  void setDpi(double v) { m_dpi = v; }

  //! trace(imageOrPath[, palette][, options]) -> vector Image
  //! options: {k, thresholds:[..], alphamax, cornerAngle, smoothness,
  //! tolerance, turdsize, background (lum, or -1 = none), dpi,
  //! colors:[c0 (lightest) .. ck-1], palette}
  Q_INVOKABLE QScriptValue trace(const QScriptValue &image,
                                 const QScriptValue &a1 = QScriptValue(),
                                 const QScriptValue &a2 = QScriptValue());

  //! statistics of the last trace: {width, height, levels:[{lum, color,
  //! styleId, paths, curves, pixels}], curves, paths, millis}
  //! writes the last trace as an SVG file (one even-odd path per tone
  //! level, light to dark, pixel coordinates)
  Q_INVOKABLE QScriptValue saveSvg(const QScriptValue &path);

  Q_PROPERTY(QScriptValue info READ getInfo)
  QScriptValue getInfo() const { return m_info; }

private:
  int m_k             = 4;
  double m_alphamax   = 1.0;
  double m_smoothness = 1.0;
  double m_tolerance  = 0.8;
  int m_turdsize      = 4;
  double m_background = 245;
  double m_dpi        = 0;
};

}  // namespace TScriptBinding

Q_DECLARE_METATYPE(TScriptBinding::BezierTracer *)

#endif
