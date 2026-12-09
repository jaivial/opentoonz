#pragma once

#ifndef BEZIERTRACER_H
#define BEZIERTRACER_H

// "Option 2" colour/tone tracer: tone levels (k-means on luminance) ->
// stacked light-to-dark binary masks -> crack-grid contour tracing ->
// corner detection + Schneider least-squares cubic Bezier fitting.
// Self-contained implementation (no potrace, BSD-compatible).

#include "scriptshapes.h"
#include "tpixel.h"

#include <vector>

namespace BezierTracer {

struct Params {
  int k                 = 4;    //!< number of tone levels (k-means)
  std::vector<double> thresholds;  //!< optional fixed luminance thresholds
  double background     = 245;  //!< lum >= this, connected to the border = bg
  bool useBackground    = true; //!< false: trace the whole picture
  int turdsize          = 4;    //!< despeckle: drop blobs/holes below area
  double cornerAngle    = 60;   //!< deg: turning angle making a corner
  double smoothness     = 1.0;  //!< gaussian sigma (px) before fitting
  double tolerance      = 0.8;  //!< max Bezier fitting error (px)
  int cornerWindow      = 3;    //!< half window (px steps) for angles
};

struct Level {
  double lum;             //!< mean luminance of the tone class
  TPixel32 color;         //!< mean colour of the tone class
  int pixelCount = 0;
  std::vector<ScriptShapes::SubPath> paths;  //!< pixel coords, y down
  int curveCount = 0;     //!< number of cubic segments
};

struct Result {
  int width = 0, height = 0;
  std::vector<Level> levels;  //!< light -> dark
};

//! rgba: width*height pixels, top row first
void trace(const std::vector<TPixel32> &rgba, int width, int height,
           const Params &p, Result &out);

}  // namespace BezierTracer

#endif
