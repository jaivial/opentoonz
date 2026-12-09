#pragma once

#ifndef SCRIPTBINDING_VECTOR_H
#define SCRIPTBINDING_VECTOR_H

#include "toonz/scriptbinding.h"
#include "tvectorimage.h"

namespace TScriptBinding {

class Palette;

//! Builds / edits a vector image (strokes, filled shapes, region fills).
class DVAPI VectorBuilder final : public Wrapper {
  Q_OBJECT
  TVectorImageP m_vi;
  double m_xf[6];  // a b c d e f : input coords -> vector units

public:
  VectorBuilder();
  ~VectorBuilder();

  WRAPPER_STD_METHODS(VectorBuilder)
  Q_INVOKABLE QScriptValue toString();

  Q_PROPERTY(int strokeCount READ getStrokeCount)
  int getStrokeCount() const;
  Q_PROPERTY(int regionCount READ getRegionCount)
  int getRegionCount() const;

  Q_INVOKABLE QScriptValue setPalette(const QScriptValue &palette);
  Q_INVOKABLE QScriptValue getPalette();

  //! subsequent coordinates are pixels (y down, origin top-left) of a
  //! width x height picture, centered on the camera, at the given dpi
  Q_INVOKABLE QScriptValue setPixelSpace(double width, double height,
                                         double dpi = 0);
  //! coordinates are OpenToonz vector units (1 inch = 53.33 units, y up)
  Q_INVOKABLE QScriptValue resetTransform();

  //! points: [{x,y,thickness}] or [[x,y,thickness]]; options {style,
  //! closed, thickness, error, corners}. Interpolated with TStroke::interpolate
  Q_INVOKABLE QScriptValue addStroke(const QScriptValue &points,
                                     const QScriptValue &options =
                                         QScriptValue());
  //! points of a cubic poly-Bezier: p0,c1,c2,p1,c1,c2,p2,... as [{x,y}] or
  //! flat [x0,y0,x1,y1,...]; options {style, closed, thickness}
  Q_INVOKABLE QScriptValue addBezier(const QScriptValue &points,
                                     const QScriptValue &options =
                                         QScriptValue());
  //! SVG path data; options {fill, stroke, strokeWidth, fillRule}
  Q_INVOKABLE QScriptValue addPath(const QString &d,
                                   const QScriptValue &options =
                                       QScriptValue());

  Q_INVOKABLE QScriptValue computeRegions();
  //! fills the region at (x,y); returns the previous style or -1
  Q_INVOKABLE QScriptValue fill(double x, double y, int styleId,
                                bool onlyEmpty = false);
  //! fills the stroke at (x,y); returns the previous style or -1
  Q_INVOKABLE QScriptValue fillStroke(double x, double y, int styleId);
  //! fills all regions (optionally only unfilled ones); returns count
  Q_INVOKABLE QScriptValue fillAll(int styleId, bool onlyUnfilled = false);
  Q_INVOKABLE QScriptValue setAutocloseTolerance(double tol);
  Q_INVOKABLE QScriptValue regionStyleAt(double x, double y);

  Q_INVOKABLE QScriptValue getImage();
  Q_INVOKABLE QScriptValue clear();

  TVectorImageP getVectorImage() const { return m_vi; }
  void setVectorImage(const TVectorImageP &vi) { m_vi = vi; }
  TPointD map(double x, double y) const;
  double mapScale() const;
};

}  // namespace TScriptBinding

Q_DECLARE_METATYPE(TScriptBinding::VectorBuilder *)

#endif
