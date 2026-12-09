// Step 1 "calco": trace each character part PNG into Bézier vectors with the fork's BezierTracer.
var dir = args[0];
var parts = ["body", "ear", "head", "arms", "hat"];
parts.forEach(function (p) {
  var pal = new Palette();
  var tr = new BezierTracer({dpi: 120});
  tr.trace(dir + "/" + p + ".png", pal, {
    thresholds: [228, 186, 144, 74],
    colors: ["#fafafa", "#cac6cd", "#a6a0a8", "#766e78", "#1a181c"],
    alphamax: 1.0, tolerance: 0.5, turdsize: 6, background: 253});
  tr.saveSvg(dir + "/" + p + ".svg");
  print("TRACED", p, JSON.stringify({paths: tr.info.paths, curves: tr.info.curves, ms: tr.info.millis}));
});
