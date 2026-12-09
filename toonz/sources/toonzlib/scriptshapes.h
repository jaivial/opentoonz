#pragma once

#ifndef SCRIPTSHAPES_H
#define SCRIPTSHAPES_H

// Internal helpers shared by the VectorBuilder, SvgImporter and BezierTracer
// script bindings: turn filled cubic Bezier "shapes" (SVG-like paths) into
// OpenToonz strokes + filled regions.

#include "tgeometry.h"
#include <vector>

class TVectorImage;
class TStroke;

namespace ScriptShapes {

//! A cubic Bezier poly-curve: pts = p0, c1, c2, p1, c1, c2, p2, ... (3n+1)
struct SubPath {
  std::vector<TPointD> pts;
  bool closed = true;
};

struct Shape {
  std::vector<SubPath> paths;
  int fillStyle      = 0;  //!< 0 = no fill
  int strokeStyle    = 0;  //!< 0 = no visible outline
  double strokeWidth = 0;  //!< full outline width (vector units)
  bool evenOdd       = true;
};

//! Affine map applied to every point (e.g. SVG pixel space -> vector units)
struct Xform {
  double a = 1, b = 0, c = 0, d = 1, e = 0, f = 0;  // x' = a x + c y + e
  TPointD operator()(const TPointD &p) const {
    return TPointD(a * p.x + c * p.y + e, b * p.x + d * p.y + f);
  }
  Xform operator*(const Xform &o) const;  //!< this after o
  double scale() const;
  static Xform pixelSpace(double width, double height, double dpi);
};

//! builds an OpenToonz stroke (quadratic chunks) from a cubic subpath.
//! thick is the outline half width. Returns 0 for empty paths.
TStroke *makeStroke(const SubPath &sp, double thick, double tolerance);

//! true if p lies inside the shape (even-odd or non-zero rule)
bool shapeContains(const Shape &shape, const TPointD &p);

//! appends shapes to the image in painter's order (each shape becomes a
//! group, so shapes don't cut each other) and fills the resulting regions.
//! Returns the number of strokes added.
int addShapes(TVectorImage *vi, const std::vector<Shape> &shapes,
              double tolerance);

//! Fill every region whose internal point is inside 'shape' (used for fills
//! of loose strokes): returns the number of regions filled.
int fillRegionsInside(TVectorImage *vi, const Shape &shape, int styleId);

//! splits an even-odd shape made of non-crossing loops into "islands": one
//! shape per outer loop with the holes directly inside it. Smaller stroke
//! groups make OpenToonz' region computation more robust.
void splitIslands(const Shape &shape, std::vector<Shape> &out);

//! parses SVG path data (M L H V C S Q T A Z, absolute and relative) into
//! cubic subpaths. Subpaths not closed by Z have closed == false.
bool parseSvgPath(const std::string &d, std::vector<SubPath> &out,
                  std::string &err);

void transformSubPaths(std::vector<SubPath> &paths, const Xform &x);

}  // namespace ScriptShapes

#endif
