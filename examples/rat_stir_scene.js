// 2D-animator workflow, final step: import the redrawn drawings (one level per layer, N drawings each),
// time them on twos in the xsheet, compose in the kitchen, render PNG + MP4. Headless.
var dir = args[0], outDir = args[1];
var man = JSON.parse(readFile(dir + "/manifest.json"));
var N = man.n, CYCLES = 3, FRAMES = N * 2 * CYCLES;
var W = 1280, H = 720, DPI = 120;
var scene = new Scene();
scene.setCamera(W, H, DPI);
scene.fps = 24;
scene.setBgColor(250, 236, 205);

function vlevel(name, build) {
  var pal = new Palette();
  var vb = new VectorBuilder(pal);
  vb.setPixelSpace(W, H, DPI);
  build(vb, pal);
  var l = scene.newLevel("Vector", name);
  l.setFrame(1, vb.getImage());
  l.setPalette(pal);
  return l;
}
var INKC = "#28201c";
var kitchen = vlevel("kitchen", function (vb, pal) {
  var T = pal.addColor(236, 214, 170), G = pal.addColor(214, 186, 140);
  for (var y = 0; y < 520; y += 64) for (var x = (y / 64) % 2 ? -32 : 0; x < W; x += 64)
    vb.addPath("M" + x + "," + y + "h60v60h-60Z", {fill: T, stroke: G, strokeWidth: 2});
});
var pot = vlevel("pot", function (vb, pal) {
  var P = pal.addColor(90, 96, 110), PL = pal.addColor(140, 148, 165), S = pal.addColor(230, 120, 60), I = pal.addColor(40, 30, 28);
  vb.addPath("M478,446 C478,548 662,548 662,446 Z", {fill: P, stroke: I, strokeWidth: 5});
  vb.addPath("M462,432 H678 V450 H462 Z", {fill: PL, stroke: I, strokeWidth: 5});
  vb.addPath("M484,436 C530,424 610,424 656,436 Z", {fill: S, stroke: I, strokeWidth: 3});
});
var counter = vlevel("counter", function (vb, pal) {
  var WD = pal.addColor(150, 98, 60), WDD = pal.addColor(110, 70, 42), I = pal.addColor(40, 30, 28);
  vb.addPath("M-10,552H1290V730H-10Z", {fill: WD, stroke: I, strokeWidth: 4});
  vb.addPath("M-10,516H1290V544H-10Z", {fill: WDD, stroke: I, strokeWidth: 4});
});
// steam: 8 drawings
var sp = new Palette(), STEAM = sp.addColor(255, 255, 255, 190);
var steam = scene.newLevel("Vector", "steam");
for (var d = 1; d <= 8; d++) {
  var sb = new VectorBuilder(sp);
  sb.setPixelSpace(W, H, DPI);
  for (var s = 0; s < 3; s++) {
    var pts = [], x0 = 510 + s * 55, ph = (d / 8) * 2 * Math.PI + s * 2.1;
    for (var k = 0; k <= 11; k++)
      pts.push({x: x0 + 14 * Math.sin(ph + k * 0.6), y: 420 - k * 17 - (d % 4) * 4, thickness: 8 * (1 - k / 13)});
    sb.addStroke(pts, {style: STEAM});
  }
  steam.setFrame(d, sb.getImage());
}
steam.setPalette(sp);

// the character: one level per layer, N redrawn drawings each (this is the animation)
var imp = new SvgImporter();
imp.dpi = DPI;
var layers = man.layers, lv = {};
layers.forEach(function (L) {
  var pal = new Palette();
  var l = scene.newLevel("Vector", "rat_" + L);
  for (var i = 1; i <= N; i++) {
    var nn = (i < 10 ? "0" : "") + i;
    l.setFrame(i, imp.load(dir + "/" + L + "_" + nn + ".svg", pal));
  }
  l.setPalette(pal);
  lv[L] = l;
});

// xsheet. Back → front: kitchen, steam, spoon, pot, body, ear, head, arms, hat, counter
var hold = [], twos = [], steamc = [];
for (var f = 0; f < FRAMES; f++) { hold.push(1); twos.push(1 + Math.floor(f / 2) % N); steamc.push(1 + Math.floor(f / 2) % 8); }
var order = [["kitchen", kitchen, hold], ["steam", steam, steamc], ["spoon", lv.spoon, twos], ["pot", pot, hold],
             ["body", lv.body, twos], ["ear", lv.ear, twos], ["head", lv.head, twos], ["arms", lv.arms, twos],
             ["hat", lv.hat, twos], ["counter", counter, hold]];
order.forEach(function (o, c) { scene.setCells(0, c, o[1], o[2]); scene.setColumnName(c, o[0]); });
var S = 0.8;
order.forEach(function (o, c) {
  if (["spoon", "body", "ear", "head", "arms", "hat"].indexOf(o[0]) >= 0) {
    scene.setParent(c, "peg1");
    scene.setKeyframe(c, 0, {scaleX: S, scaleY: S});
  }
});
scene.setKeyframe("peg1", 0, {xpx: parseFloat(args[2]), ypx: parseFloat(args[3])});

scene.save(outDir + "/rat_stir.tnz");
var n = scene.render(outDir + "/rat_stir.png", {from: 0, to: FRAMES - 1});
var m = scene.render(outDir + "/rat_stir.mp4");
print("RESULT", JSON.stringify({drawings_per_layer: N, frames: FRAMES, png: n, mp4: m}));
