# OpenToonz CLI scripting fork — notes

Branch `cli-scripting`. Goal: drive OpenToonz completely from scripts, headless
(`QT_QPA_PLATFORM=offscreen`, no X display), for AI agents.

## Build (Fedora 45)

```sh
# 1. dependencies (doc/how_to_build_linux.md, Fedora section) + libtiff-devel
sudo dnf install gcc gcc-c++ automake libtool make git cmake ninja-build boost boost-devel \
  SuperLU SuperLU-devel lz4-devel xz-devel libusb1-devel lzo-devel libjpeg-turbo-devel \
  turbojpeg-devel glew glew-devel freeglut freeglut-devel freetype-devel libpng-devel \
  blas blas-devel json-c-devel opencv-devel libmypaint-devel qt5-qtbase-devel qt5-qtsvg \
  qt5-qtsvg-devel qt5-qtscript qt5-qtscript-devel qt5-qttools qt5-qttools-devel \
  qt5-qttools-static qt5-qtmultimedia qt5-qtmultimedia-devel qt5-qtserialport-devel \
  qt5-qtwayland pkgconf-pkg-config libtiff-devel

# 2. bundled (patched) libtiff
cd thirdparty/tiff-4.0.3 && ./configure --with-pic --disable-jbig && make -j$(nproc) && cd ../..

# 3. OpenToonz
mkdir -p toonz/build && cd toonz/build
cmake ../sources -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
ninja -j$(nproc)            # full build, ~15 min on 16 cores
ninja toonzscript           # only the CLI runner (+ the libraries it needs)
```

Binaries land in `toonz/build/bin/` (`OpenToonz`, `tcomposer`, `toonzscript`, ...)
and run from the build tree (RPATH), the system OpenToonz RPM is untouched.

## Runtime stuff folder

OpenToonz needs a "stuff" folder (profiles, library, config). To avoid touching
the shared `~/.config/OpenToonz/stuff` of the system install, the fork uses a
private copy:

```sh
cp -r stuff runtime/stuff          # runtime/ is git-ignored
export TOONZROOT=$PWD/runtime/stuff   # or: toonzscript --stuff runtime/stuff ...
```

Without `--stuff`/`$TOONZROOT`, `toonzscript` falls back to the folder
registered in `~/.config/OpenToonz/SystemVar.ini` (same as the GUI).

## toonzscript

```
toonzscript [--stuff DIR] script.js [args...]
toonzscript [--stuff DIR] -e 'code' [args...]     # prints the value of the last expression
toonzscript [--stuff DIR] - [args...] < script.js
```

* Defaults to `QT_QPA_PLATFORM=offscreen`; needs no X/Wayland display, no GL.
* QScriptEngine runs on the main thread (no worker thread / evaluateOnMainThread).
* Exit code: 0 on success, 1 on uncaught JS exception (message, file:line and
  backtrace on stderr), `n` on `exit(n)`, 2 usage error, 3 stuff folder missing.
* Globals: `print(...)` (stdout), `warning(...)` (stderr), `run(path)` (relative to
  the calling script), `exit(code)`, `args` (array of strings), `scriptPath`,
  `readFile(path)`, `writeFile(path, text)`, plus all bindings below.

Headless OpenGL: OpenToonz rasterizes vector images (render, scene icons,
`Rasterizer`) with legacy OpenGL through `TOfflineGL`, whose Linux backend
(`QtOfflineGL`) needs a Qt GL context, i.e. a windowing system - with
`QT_QPA_PLATFORM=offscreen` it segfaults. `toonzscript` therefore installs its
own `TOfflineGL` backend (`toonzscript/eglofflinegl.cpp`): an EGL context on
Mesa's *surfaceless* platform (no X, no Wayland, no GPU needed: llvmpipe) that
renders into a framebuffer object. It is used automatically when the Qt
platform is `offscreen` (force it with `TOONZSCRIPT_GL=egl`, disable with
`TOONZSCRIPT_GL=qt`). Note: `eglBindAPI` is per thread, it is re-bound for
contexts created on render worker threads.

Other headless details handled by `toonzscript`: the sandbox project is created
when missing (scenes outside a project load/save against it), ffmpeg is
autodetected for mp4/webm/gif output, `std::_Exit` avoids crashes in static
destructors.

`OpenToonz file.toonzscript` (the GUI binary) was also patched
(`toonz/main.cpp`): the script runs before the main window is created, without
`glutInit`, keeps the event loop running and returns 0/1. It works with
`QT_QPA_PLATFORM=offscreen` for non-rendering scripts; use `toonzscript` for
anything that renders vectors.

## API reference (new / changed bindings)

All coordinates are OpenToonz vector units (1 inch = 53.333 units, origin at
the camera centre, y up) unless a *pixel space* is set; frame / row / column
indices are 0-based (as in the existing `Scene.setCell`); colours are
`(r,g,b[,a])` 0-255, `[r,g,b,a]`, `{r,g,b,a}` or a CSS name/`#rrggbb`.

### Palette
```js
var p = new Palette();              // default palette (style 0 none, 1 black)
var p2 = new Palette("x.tpl");      // load .tpl (or the palette of a .pli)
var red = p.addColor(255, 0, 0);    // -> style id; also addColor("#ff0000"), addColor([r,g,b,a])
p.findOrAddColor(255, 0, 0);        // existing id if the colour is present
p.setColor(red, 200, 0, 0, 255); p.getColor(red);   // {r,g,b,a}
p.styleCount; p.name = "chef"; p.save("x.tpl"); p.clone();
level.getPalette(); level.setPalette(p);            // Level additions
```

### VectorBuilder (strokes, Beziers, fills)
```js
var vb = new VectorBuilder(palette);   // or new VectorBuilder(vectorImage) to edit, or ()
vb.setPixelSpace(w, h, dpi);           // following coords: pixels, y down, (0,0) = top-left
vb.resetTransform();                   // back to vector units
vb.addStroke([{x,y,thickness}, ...], {style: id|colour, closed: bool, thickness: 1, error: 0.1, corners: true})
                                       // TStroke::interpolate through the points -> stroke index
vb.addBezier([x0,y0, c1x,c1y, c2x,c2y, x1,y1, ...] or [{x,y},...],  // 3n+1 points
             {style, closed, thickness, tolerance})  // cubic -> quadratic chunks (TStroke)
vb.addPath("M..C..Z", {fill: id|colour, stroke: id|colour, strokeWidth: 1, fillRule: "evenodd"|"nonzero"})
                                       // filled SVG path, own stroke group, regions filled by rule
vb.computeRegions();                   // -> region count
vb.fill(x, y, styleId[, onlyEmpty]);   // fill tool (areas): previous style or -1
vb.fillStroke(x, y, styleId);          // fill tool (lines)
vb.fillAll(styleId[, onlyUnfilled]);   // -> number of regions filled
vb.setAutocloseTolerance(t); vb.regionStyleAt(x, y);
vb.strokeCount; vb.regionCount; vb.getPalette(); vb.getImage();  // Image shares the TVectorImage
vb.clear();
```
`Image` additions: `img.pixel(x, y)` -> `{r,g,b,a}` (raster, y from top),
`img.strokeCount`, `img.regionCount` (vector).

### Scene: camera, output, render
```js
scene.setCamera(1920, 1080, 120);      // pixels + dpi (camera size = px/dpi inches)
scene.getCamera();                     // {width,height,dpi,widthInch,heightInch}
scene.fps = 24;
scene.setBgColor(255, 255, 255, 255);
scene.setOutput("/out/shot.png", {from: 0, to: 23, step: 1, shrink: 1});
scene.getOutput();                     // {path,from,to,step,fps,format}
scene.render();                        // synchronous, -> number of frames written
scene.render("/out/shot.png", {from, to, step, shrink, threads});  // shot.0001.png ...
scene.render("/out/shot.mp4");         // mp4/webm/gif/... through OpenToonz's ffmpeg writers
scene.save("/out/shot.tnz");           // now also saves modified levels ($scenefolder/<name>.pli)
scene.setCells(row, col, level, [fid, fid, ...]);
```
The old `Renderer` binding works again (`onRenderFinished` did not override
the virtual, so `renderScene`/`renderFrame` never returned).

### Scene: stage objects / keyframes
```js
// target: column index | "col1" | "peg1" (pegbar 1) | "camera" | "table"
scene.setKeyframe(target, frame, {x, y /*inch*/, xpx, ypx /*camera px*/, angle /*deg*/,
                                  scale, scaleX, scaleY /*1 = 100%*/, shearX, shearY, z, so},
                  "linear" | "speedinout" | "easeinout" | "constant");   // -> channels set
scene.getValue(target, "x", frame);    // interpolated value (any channel name above)
scene.setParent(1, "peg1");            // column 1 hangs from pegbar 1
scene.setColumnOpacity(col, 0..255);   // static (no animatable opacity channel in OpenToonz)
scene.setColumnName(col, "chef");
```

### SvgImporter
```js
var imp = new SvgImporter(); imp.dpi = 120; imp.tolerance = 0.01;
var img = imp.load("chef.svg", palette);   // or imp.parse(svgText, palette) -> vector Image
imp.width; imp.height; imp.shapeCount;
```
Supported: `path` (M L H V C S Q T A Z, abs/rel), `rect`, `circle`, `ellipse`,
`line`, `polyline`, `polygon`, nested `g` with `transform`
(matrix/translate/scale/rotate/skew), `viewBox`, `fill`/`stroke` (#hex, names,
`rgb()`/`rgba()`), `fill-rule`, `stroke-width`, `opacity`/`fill-opacity`/
`stroke-opacity`, `style=""`. Each SVG shape becomes one stroke group (strokes
of thickness 0, or the stroke width/colour), its regions are filled according
to the fill rule, painter's order is preserved. Not supported: gradients
(grey fill), clip paths/masks, text, `use`, CSS stylesheets.

### BezierTracer ("option 2" tracer)
```js
var tr = new BezierTracer({k: 5, alphamax: 1.0, smoothness: 1.0, tolerance: 0.6,
                           turdsize: 4, background: 245, dpi: 120});
var img = tr.trace(imageOrPath, palette, {
    k: 5,                 // tone levels (1D k-means on luminance inside the figure)
    thresholds: [200,120,60],  // instead of k-means: fixed luminance cuts
    alphamax: 1.0,        // potrace-like: corner if turning angle > 40+60*alphamax deg
    cornerAngle: 100,     // ...or give the angle directly
    smoothness: 1.0,      // gaussian sigma (px) removing the pixel staircase
    tolerance: 0.6,       // max Bezier fitting error (px)
    turdsize: 4,          // despeckle: blobs/holes smaller than this (px^2) dropped
    background: 245,      // lum >= this and connected to the border = background; -1 = none
    colors: ["#fafafa", "#cac6cd", ...]   // optional palette mapping, light -> dark
});
tr.info;   // {width,height,paths,curves,strokes,millis,levels:[{lum,color,styleId,paths,curves,pixels}]}
tr.saveSvg("trace.svg");   // the fitted curves as SVG (one even-odd path per level)
```
Algorithm (`toonzlib/beziertracer.cpp`, own code, BSD like the rest of
OpenToonz - potrace is GPL and is **not** used or linked):
1. composite on white, luminance; figure mask = not (near-white connected to
   the border); despeckle.
2. k-means on the 256-bin luminance histogram (or fixed thresholds), levels
   ordered light -> dark; colour of a level = mean colour of its pixels (or
   `colors`).
3. stacked masks: level 0 = whole figure, level i = pixels at least as dark as
   level i -> painted light to dark there are no gaps between layers.
4. crack-grid contour tracing of each mask (outer loops and holes; at saddle
   vertices the two loops are pulled 0.25 px apart so strokes never touch).
5. corners = local maxima of the turning angle over a +-3 px window above
   `cornerAngle`; gaussian smoothing between corners (corners stay sharp);
   Schneider's least-squares cubic fitting with Newton reparameterisation and
   recursive splitting until the error is below `tolerance`.
6. each level is split into islands (outer loop + its holes); every island is
   a stroke group of 0-thickness closed strokes whose regions get the level
   style (even-odd), giving a normal OpenToonz vector level (.pli).

## Tests (all headless: `unset DISPLAY; QT_QPA_PLATFORM` defaults to offscreen)

```
$ tests/run_all.sh
PASS test_palette
PASS test_vector
PASS test_animation
PASS test_svg
{"mae": 2.789, "edge_precision": 0.9998, "edge_recall": 0.9985, "edge_f1": 0.9992, "size": [590, 744]}
PASS svg_vs_rsvg
PASS qa_tracer {"mae": 3.554, "edge_precision": 1.0, "edge_recall": 0.9955, "edge_f1": 0.9978, "size": [590, 521]}
```
* `test_palette.js` - create/add/find/set colours, save/reload .tpl, errors.
* `test_vector.js` - strokes from points (closed, thickness), cubic Bezier,
  open line, `computeRegions`/`fill`/`regionStyleAt`, SVG path with an
  even-odd hole, .pli round trip, .tnz save, render + pixel checks.
* `test_animation.js` - pegbar + column keyframes (linear/easeinout), parent,
  12-frame PNG sequence (disc centroid moves 60 -> 260 px and grows), MP4
  (h264 320x240, 12 frames), `Renderer.renderFrame`, reload of the saved
  .tnz (levels saved next to it) and re-render.
* `test_svg.js` + `compare.py` - imports `~/ratchef/out3/it3.svg`, renders it
  1:1 and compares with `rsvg-convert`: MAE 2.79, edge F1 0.999.
* `qa_tracer.sh` (milestone 4c) - traces `~/ratchef/out3/it3_color.png`
  (k=5, alphamax 1, smoothness 1, tolerance 0.6, turdsize 4) -> 52 paths,
  1819 cubic curves, ~0.1 s -> saves `trace.pli` + `trace.tnz` -> renders
  `trace.0001.png` headless -> compare with the input:
  **MAE 3.55 (target <= 15), edge F1 0.998 (target >= 0.85)**.
  Iterations: first version MAE 7.14 (whole fur layer unfilled: region
  internal point inside a hole), voting fill MAE 4.27, per-level offset for
  coincident strokes MAE 3.55. The SVG of the same curves rendered by
  rsvg gives MAE 1.89 / F1 0.999 (the remaining gap is OpenToonz' AA).

Cross-checks:
* the saved `trace.tnz` + `trace.pli` rendered by the *unmodified* upstream
  `tcomposer` (under xvfb-run, it needs a display) gives MAE 3.76 / F1 0.998:
  the files are standard and the region fills survive the .pli round trip.
* `toonzscript tests/test_tracer.js ~/ratchef/ref/kitchen_hi.png kitchen
  '{"k":8,"background":-1}'` (1920x1182 RGBA, whole picture): 221 paths, 4451
  curves in 0.8 s, MAE 2.20, edge F1 0.925.

`compare.py rendered ref [--tol 2] [--max-mae M] [--min-f1 F]`: images
composited on white, luminance MAE, Canny edges matched within `tol` px.

## Examples

`examples/ratchef_anim.js [chef.svg] [outdir]`: imports the rat chef SVG,
adds a VectorBuilder shadow, parents the chef to a pegbar that hops twice with
squash & stretch (easeinout keyframes on pegbar + column), 24 frames at 24 fps
-> `ratchef_anim.0001-0024.png` and `ratchef_anim.mp4` (960x720, h264) + .tnz.

## Known issues / limitations

* OpenToonz' region computation misbehaves when strokes of *different groups*
  are exactly coincident (both regions end up unfilled). The tracer shifts
  each tone level by 0.02 px to avoid it; SVGs with exactly duplicated
  outlines in different shapes can still hit it.
* Column opacity is static: OpenToonz stage objects have no opacity channel
  (an animated fade would need a Transparency fx; fx editing is not bound).
* `toonzscript` renders vectors through EGL surfaceless (Mesa); on systems
  without libEGL/Mesa only non-rendering scripts work. `tcomposer` and the GUI
  binary still need a display (or xvfb) to rasterize vectors.
* SVG: no gradients, clipping, text, `<use>`, stylesheets.
* Relative paths in `Scene.save/load` are relative to the project scenes
  folder (upstream behaviour); use absolute paths.
