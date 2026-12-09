#pragma once

#ifndef SCRIPTBINDING_SVG_H
#define SCRIPTBINDING_SVG_H

#include "toonz/scriptbinding.h"

namespace TScriptBinding {

//! Imports SVG documents (path/rect/circle/ellipse/line/polyline/polygon,
//! groups with transforms, fill/stroke colours, fill-rule, opacity) into a
//! vector image whose palette gets one style per colour.
class DVAPI SvgImporter final : public Wrapper {
  Q_OBJECT
  double m_dpi       = 0;
  double m_tolerance = 0.01;
  double m_width = 0, m_height = 0;
  int m_shapeCount = 0;

public:
  SvgImporter();
  ~SvgImporter();

  WRAPPER_STD_METHODS(SvgImporter)
  Q_INVOKABLE QScriptValue toString();

  //! dpi used to map SVG pixels to OpenToonz units (0 = Stage::standardDpi);
  //! use the camera dpi so that 1 SVG px = 1 rendered px
  Q_PROPERTY(double dpi READ getDpi WRITE setDpi)
  double getDpi() const { return m_dpi; }
  void setDpi(double v) { m_dpi = v; }
  Q_PROPERTY(double tolerance READ getTolerance WRITE setTolerance)
  double getTolerance() const { return m_tolerance; }
  void setTolerance(double v) { m_tolerance = v; }

  //! size of the last imported document (SVG px) and its number of shapes
  Q_PROPERTY(double width READ getWidth)
  double getWidth() const { return m_width; }
  Q_PROPERTY(double height READ getHeight)
  double getHeight() const { return m_height; }
  Q_PROPERTY(int shapeCount READ getShapeCount)
  int getShapeCount() const { return m_shapeCount; }

  //! load(path[, palette]) -> vector Image. Colours are added to the palette
  //! (a new one if omitted) and reused when already present.
  Q_INVOKABLE QScriptValue load(const QScriptValue &path,
                                const QScriptValue &palette = QScriptValue());
  //! same as load() from SVG text
  Q_INVOKABLE QScriptValue parse(const QString &svg,
                                 const QScriptValue &palette = QScriptValue());

private:
  QScriptValue doImport(const QByteArray &data, const QScriptValue &palette);
};

}  // namespace TScriptBinding

Q_DECLARE_METATYPE(TScriptBinding::SvgImporter *)

#endif
