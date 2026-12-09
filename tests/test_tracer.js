// BezierTracer QA: trace a raster into filled Bezier tone layers, save
// .pli/.tnz, render headless at 1:1. tests/qa_tracer.sh compares the render.
// usage: toonzscript test_tracer.js [input.png] [outName] [optionsJSON]
run("lib.js");
var src = args.length > 0 ? args[0] : "/home/" + "jaime/ratchef/out3/it3_color.png";
var name = args.length > 1 ? args[1] : "trace";
var opts = args.length > 2 ? JSON.parse(args[2]) : {};
var DPI = 120;
var input = new Image(src);
var tr = new BezierTracer({k: 5, alphamax: 1.0, smoothness: 1.0, tolerance: 0.6, turdsize: 4, dpi: DPI});
for (var key in opts) tr[key] = opts[key];
var pal = new Palette();
var img = tr.trace(input, pal, opts);
var info = tr.info;
print("trace:", tr, "->", info.paths, "paths,", info.curves, "cubic curves,",
      info.strokes, "strokes in", info.millis, "ms");
for (var i = 0; i < info.levels.length; i++) {
  var l = info.levels[i];
  print("  level", i, "lum", Math.round(l.lum), "style", l.styleId, "paths", l.paths, "curves", l.curves);
}
assert(info.curves > 0, "curves traced");
img.save(OUT + "/" + name + ".pli");

var scene = new Scene();
scene.setCamera(input.width, input.height, DPI);
scene.setBgColor(255, 255, 255, 255);
var level = scene.newLevel("Vector", name);
level.setFrame(1, img);
level.setPalette(pal);
scene.setCell(0, 0, level, 1);
scene.save(OUT + "/" + name + ".tnz");
assertEq(scene.render(OUT + "/" + name + ".png"), 1, "render");
print("tracer OK");
