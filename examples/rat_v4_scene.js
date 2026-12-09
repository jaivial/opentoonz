// v4 (articulated, every drawing redrawn from a skeleton pose). staging: medium shot, rat big on the right third, pot (back/soup + front wall) on the left with the spoon
// inside the soup, swirl + steam drawings, window for balance. Rat = ONE level, exposure (ones/twos) from manifest.
var dir = args[0], outDir = args[1], mode = args[2] || "full";   // mode "norat" → render frame 1 without the rat
var man = JSON.parse(readFile(dir + "/manifest.json"));
var FRAMES = man.frames, W = 1280, H = 720, DPI = 120;
var S = 1.0, XPX = 0, YPX = 0;
var scene = new Scene();
scene.setCamera(W, H, DPI);
scene.fps = 24;
scene.setBgColor(70, 104, 102);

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
var wall = vlevel("wall", function (vb, pal) {
  var T = pal.addColor(84, 122, 118), G = pal.addColor(62, 94, 92), I = pal.addColor(40, 30, 28),
      FR = pal.addColor(214, 196, 160), SKY = pal.addColor(170, 214, 236), SKY2 = pal.addColor(206, 232, 244),
      SH = pal.addColor(120, 80, 52), J1 = pal.addColor(226, 150, 60), J2 = pal.addColor(190, 70, 60);
  for (var y = 0; y < 640; y += 58) for (var x = (y / 58) % 2 ? -29 : 0; x < W; x += 58)
    vb.addPath("M" + (x + 1) + "," + (y + 1) + "h54v54h-54Z", {fill: T, stroke: G, strokeWidth: 3});
  // window (top-left) balances the rat on the right
  vb.addPath("M56,46H352V292H56Z", {fill: FR, stroke: I, strokeWidth: 5});
  vb.addPath("M74,64H198V168H74Z", {fill: SKY, stroke: I, strokeWidth: 3});
  vb.addPath("M212,64H334V168H212Z", {fill: SKY2, stroke: I, strokeWidth: 3});
  vb.addPath("M74,182H198V274H74Z", {fill: SKY2, stroke: I, strokeWidth: 3});
  vb.addPath("M212,182H334V274H212Z", {fill: SKY, stroke: I, strokeWidth: 3});
  // little shelf with jars under the window
  vb.addPath("M40,330H380V344H40Z", {fill: SH, stroke: I, strokeWidth: 4});
  vb.addPath("M70,280C70,270 110,270 110,280V328H70Z", {fill: J1, stroke: I, strokeWidth: 4});
  vb.addPath("M130,296C130,288 160,288 160,296V328H130Z", {fill: J2, stroke: I, strokeWidth: 4});
});
var CX = Math.round(man.pot[0]), RY = Math.round(man.pot[1]) - 6, RX = Math.round(man.pot_rx);
var potBack = vlevel("pot_back", function (vb, pal) {
  var IN = pal.addColor(52, 56, 66), RIM = pal.addColor(150, 158, 176), I = pal.addColor(36, 30, 30), SOUP = pal.addColor(222, 116, 54);
  vb.addPath("M" + (CX - RX) + "," + RY + " C" + (CX - RX) + "," + (RY - 38) + " " + (CX + RX) + "," + (RY - 38) + " " + (CX + RX) + "," + RY +
             " C" + (CX + RX) + "," + (RY + 38) + " " + (CX - RX) + "," + (RY + 38) + " " + (CX - RX) + "," + RY + "Z", {fill: RIM, stroke: I, strokeWidth: 5});
  vb.addPath("M" + (CX - RX + 12) + "," + (RY + 2) + " C" + (CX - RX + 12) + "," + (RY - 28) + " " + (CX + RX - 12) + "," + (RY - 28) + " " + (CX + RX - 12) + "," + (RY + 2) +
             " C" + (CX + RX - 12) + "," + (RY + 30) + " " + (CX - RX + 12) + "," + (RY + 30) + " " + (CX - RX + 12) + "," + (RY + 2) + "Z", {fill: IN, stroke: I, strokeWidth: 3});
  vb.addPath("M" + (CX - RX + 22) + "," + (RY + 8) + " C" + (CX - RX + 22) + "," + (RY - 16) + " " + (CX + RX - 22) + "," + (RY - 16) + " " + (CX + RX - 22) + "," + (RY + 8) +
             " C" + (CX + RX - 22) + "," + (RY + 30) + " " + (CX - RX + 22) + "," + (RY + 30) + " " + (CX - RX + 22) + "," + (RY + 8) + "Z", {fill: SOUP});
});
// soup swirl: 12 drawings, rotating highlight strokes on the soup surface
var swp = new Palette(), SW = swp.addColor(250, 176, 110), SW2 = swp.addColor(180, 80, 36);
var swirl = scene.newLevel("Vector", "swirl");
for (var d = 1; d <= 12; d++) {
  var sb = new VectorBuilder(swp);
  sb.setPixelSpace(W, H, DPI);
  for (var s = 0; s < 3; s++) {
    var pts = [], a0 = -2 * Math.PI * d / 12 + s * 2.1;
    for (var k = 0; k <= 10; k++) {
      var a = a0 + k * 0.16, r = 0.35 + 0.18 * s;
      pts.push({x: CX + (RX - 30) * r * Math.cos(a), y: RY + 8 + 18 * r * Math.sin(a), thickness: 4.5 * Math.sin(Math.PI * k / 10) + 0.5});
    }
    sb.addStroke(pts, {style: s === 1 ? SW2 : SW});
  }
  swirl.setFrame(d, sb.getImage());
}
swirl.setPalette(swp);
var potFront = vlevel("pot_front", function (vb, pal) {
  var P = pal.addColor(92, 98, 116), PL = pal.addColor(124, 132, 152), I = pal.addColor(36, 30, 30);
  vb.addPath("M" + (CX - RX) + "," + RY + " C" + (CX - RX) + "," + (RY + 38) + " " + (CX + RX) + "," + (RY + 38) + " " + (CX + RX) + "," + RY +
             " L" + (CX + RX - 6) + "," + (RY + 110) + " C" + (CX + RX - 30) + "," + (RY + 150) + " " + (CX - RX + 30) + "," + (RY + 150) + " " + (CX - RX + 6) + "," + (RY + 110) + "Z",
             {fill: P, stroke: I, strokeWidth: 5});
  vb.addPath("M" + (CX - RX + 26) + "," + (RY + 40) + " C" + (CX - 40) + "," + (RY + 52) + " " + (CX - 40) + "," + (RY + 52) + " " + (CX - 30) + "," + (RY + 52) +
             " L" + (CX - 34) + "," + (RY + 64) + " C" + (CX - 60) + "," + (RY + 64) + " " + (CX - RX + 30) + "," + (RY + 54) + " " + (CX - RX + 26) + "," + (RY + 52) + "Z", {fill: PL});
  vb.addPath("M" + (CX - RX - 34) + "," + (RY + 12) + " C" + (CX - RX - 54) + "," + (RY + 12) + " " + (CX - RX - 54) + "," + (RY + 40) + " " + (CX - RX - 2) + "," + (RY + 40) + "Z", {fill: P, stroke: I, strokeWidth: 4});
  vb.addPath("M" + (CX + RX + 34) + "," + (RY + 12) + " C" + (CX + RX + 54) + "," + (RY + 12) + " " + (CX + RX + 54) + "," + (RY + 40) + " " + (CX + RX + 2) + "," + (RY + 40) + "Z", {fill: P, stroke: I, strokeWidth: 4});
});
var counter = vlevel("counter", function (vb, pal) {
  var WD = pal.addColor(156, 102, 62), WDD = pal.addColor(112, 72, 44), I = pal.addColor(40, 30, 28);
  vb.addPath("M-10,684H1290V730H-10Z", {fill: WD, stroke: I, strokeWidth: 4});
  vb.addPath("M-10,662H1290V678H-10Z", {fill: WDD, stroke: I, strokeWidth: 4});
});
var sp = new Palette(), STEAM = sp.addColor(255, 255, 255, 170);
var steam = scene.newLevel("Vector", "steam");
for (var d2 = 1; d2 <= 8; d2++) {
  var stb = new VectorBuilder(sp);
  stb.setPixelSpace(W, H, DPI);
  for (var s2 = 0; s2 < 2; s2++) {
    var p2 = [], x0 = CX - 70 + s2 * 60, ph = (d2 / 8) * 2 * Math.PI + s2 * 2.1;
    for (var k2 = 0; k2 <= 10; k2++) p2.push({x: x0 + 12 * Math.sin(ph + k2 * 0.6), y: RY - 30 - k2 * 22 - (d2 % 4) * 5, thickness: 9 * (1 - k2 / 12)});
    stb.addStroke(p2, {style: STEAM});
  }
  steam.setFrame(d2, stb.getImage());
}
steam.setPalette(sp);

var imp = new SvgImporter();
imp.dpi = DPI;
var rpal = new Palette(), rat = scene.newLevel("Vector", "rat");
for (var i = 1; i <= man.n; i++) {
  var nn = ("00" + i).slice(-3);
  rat.setFrame(i, imp.load(dir + "/rat_" + nn + ".svg", rpal));
}
rat.setPalette(rpal);

var hold = [], swc = [], stc = [];
for (var f = 0; f < FRAMES; f++) { hold.push(1); swc.push(1 + Math.floor(f / 2) % 12); stc.push(1 + Math.floor(f / 3) % 8); }
var ratCells = man.xsheet;
if (mode === "norat") ratCells = [];
var order = [["wall", wall, hold], ["steam", steam, stc], ["pot_back", potBack, hold], ["swirl", swirl, swc],
             ["rat", rat, ratCells], ["pot_front", potFront, hold], ["counter", counter, hold]];
order.forEach(function (o, c) { if (o[2].length) scene.setCells(0, c, o[1], o[2]); scene.setColumnName(c, o[0]); });
scene.setParent(4, "peg1");
scene.setKeyframe(4, 0, {scaleX: S, scaleY: S});
scene.setKeyframe("peg1", 0, {xpx: XPX, ypx: YPX});

var tag = mode === "norat" ? "norat" : "rat_v4";
scene.save(outDir + "/" + tag + ".tnz");
var n = scene.render(outDir + "/" + tag + ".png", mode === "norat" ? {from: 0, to: 0} : {from: 0, to: FRAMES - 1});
var m = mode === "norat" ? 0 : scene.render(outDir + "/" + tag + ".mp4");
print("RESULT", JSON.stringify({rat_drawings: man.n, frames: FRAMES, png: n, mp4: m}));
