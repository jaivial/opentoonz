// Test run 2026-12-09: raster rat chef → live BezierTracer → vector level, kitchen drawn
// with VectorBuilder, steam animated frame-by-frame, pegbar keyframes → PNG + MP4. Headless.
var src = args[0], outDir = args[1];
var W = 1280, H = 720, DPI = 120, FRAMES = 48;
var t0 = Date.now();

var scene = new Scene();
scene.setCamera(W, H, DPI);
scene.fps = 24;
scene.setBgColor(250, 236, 205);

// 1) trace the raster rat with the fork's own Bézier tracer
var ratPal = new Palette();
var tr = new BezierTracer({k: 5, alphamax: 1.0, tolerance: 0.6, turdsize: 4, background: 245, dpi: DPI});
var ratImg = tr.trace(src, ratPal, {});
var info = tr.info;
print("TRACE", JSON.stringify({w: info.width, h: info.height, paths: info.paths, curves: info.curves, ms: info.millis, levels: info.levels.length}));
tr.saveSvg(outDir + "/rat_traced.svg");
var rat = scene.newLevel("Vector", "rat");
rat.setFrame(1, ratImg);
rat.setPalette(ratPal);

// 2) kitchen set: wall tiles, counter, stove with pot (VectorBuilder paths)
var kp = new Palette();
var TILE = kp.addColor(236, 214, 170), GROUT = kp.addColor(214, 186, 140), WOOD = kp.addColor(150, 98, 60),
    WOODD = kp.addColor(110, 70, 42), INK = kp.addColor(40, 30, 28), POT = kp.addColor(90, 96, 110),
    POTL = kp.addColor(140, 148, 165), FLAME = kp.addColor(255, 150, 40), FLAME2 = kp.addColor(255, 220, 90),
    SOUP = kp.addColor(230, 120, 60);
var vb = new VectorBuilder(kp);
vb.setPixelSpace(W, H, DPI);
for (var y = 0; y < 520; y += 64) for (var x = (y / 64) % 2 ? -32 : 0; x < W; x += 64)
  vb.addPath("M" + x + "," + y + "h60v60h-60Z", {fill: TILE, stroke: GROUT, strokeWidth: 2});
// pot on the right
vb.addPath("M860,410 C860,520 1120,520 1120,410 Z", {fill: POT, stroke: INK, strokeWidth: 5});
vb.addPath("M845,400 H1135 V418 H845 Z", {fill: POTL, stroke: INK, strokeWidth: 5});
vb.addPath("M870,404 C930,380 1050,380 1110,404 Z", {fill: SOUP, stroke: INK, strokeWidth: 3});
vb.addPath("M930,520 C950,490 970,520 990,490 C1010,520 1030,490 1050,520 Z", {fill: FLAME, stroke: INK, strokeWidth: 3});
vb.addPath("M960,520 C975,505 990,520 1005,505 C1015,520 1025,510 1030,520 Z", {fill: FLAME2});
// counter goes on its own front level; no shared/overlapping outlines (fork fill limitation)
var cb = new VectorBuilder(kp);
cb.setPixelSpace(W, H, DPI);
cb.addPath("M-10,552H1290V730H-10Z", {fill: WOOD, stroke: INK, strokeWidth: 4});
cb.addPath("M-10,516H1290V544H-10Z", {fill: WOODD, stroke: INK, strokeWidth: 4});
var counter = scene.newLevel("Vector", "counter");
counter.setFrame(1, cb.getImage());
counter.setPalette(kp);
var set = scene.newLevel("Vector", "kitchen");
set.setFrame(1, vb.getImage());
set.setPalette(kp);

// 3) steam: 8 drawings (frame-by-frame), wavy strokes rising from the pot
var sp = new Palette();
var STEAM = sp.addColor(255, 255, 255, 190);
var steam = scene.newLevel("Vector", "steam");
for (var d = 1; d <= 8; d++) {
  var sb = new VectorBuilder(sp);
  sb.setPixelSpace(W, H, DPI);
  for (var s = 0; s < 3; s++) {
    var pts = [];
    var x0 = 930 + s * 60, ph = (d / 8) * 2 * Math.PI + s * 2.1;
    for (var k = 0; k <= 12; k++) {
      var yy = 380 - k * 18 - (d % 4) * 4;
      pts.push({x: x0 + 16 * Math.sin(ph + k * 0.6), y: yy, thickness: 9 * (1 - k / 14)});
    }
    sb.addStroke(pts, {style: STEAM});
  }
  steam.setFrame(d, sb.getImage());
}
steam.setPalette(sp);

// 4) xsheet: kitchen, steam (cycled on twos), rat
var hold = [], cyc = [];
for (var i = 0; i < FRAMES; i++) { hold.push(1); cyc.push(1 + (Math.floor(i / 2) % 8)); }
scene.setCells(0, 0, set, hold);
scene.setCells(0, 1, steam, cyc);
scene.setCells(0, 2, rat, hold);
scene.setCells(0, 3, counter, hold);
scene.setColumnName(0, "kitchen"); scene.setColumnName(1, "steam"); scene.setColumnName(2, "rat"); scene.setColumnName(3, "counter");

// 5) rat on pegbar: walks in from the left, stops, two happy hops with squash & stretch
scene.setParent(2, "peg1");
scene.setKeyframe("peg1", 0, {xpx: -520, ypx: -30}, "easeinout");
scene.setKeyframe("peg1", 18, {xpx: -160, ypx: -30}, "easeinout");
var hop = [[18, -30, 1.0, 1.0, 0], [21, -40, 1.06, 0.92, 0], [25, 40, 0.96, 1.05, -4], [29, -40, 1.06, 0.92, 0],
           [33, 40, 0.96, 1.05, 4], [37, -40, 1.06, 0.92, 0], [41, -30, 1.0, 1.0, 0], [47, -30, 1.0, 1.0, 0]];
hop.forEach(function (k) {
  scene.setKeyframe("peg1", k[0], {ypx: k[1], angle: k[4]}, "easeinout");
  scene.setKeyframe(2, k[0], {scaleX: 0.62 * k[2], scaleY: 0.62 * k[3]}, "easeinout");
});
for (var f = 0; f < 18; f += 3)  // walk bob
  scene.setKeyframe(2, f, {scaleX: 0.62, scaleY: 0.62 * (f % 6 ? 1.02 : 0.98)}, "easeinout");

scene.save(outDir + "/kitchen_test.tnz");
var n = scene.render(outDir + "/kitchen_test.png", {from: 0, to: FRAMES - 1});
var m = scene.render(outDir + "/kitchen_test.mp4");
print("RESULT", JSON.stringify({png_frames: n, mp4_frames: m, seconds: (Date.now() - t0) / 1000}));
