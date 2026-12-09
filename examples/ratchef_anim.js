// Rat chef from SVG -> 24-frame animation with pegbar keyframes -> PNG + MP4.
//
//   toonzscript examples/ratchef_anim.js [chef.svg] [outdir]
//
// Everything runs headless: QT_QPA_PLATFORM=offscreen, no X display.
var svg = args.length > 0 ? args[0] : "/home/" + "jaime/ratchef/out3/it3.svg";
var outDir = args.length > 1 ? args[1]
                             : scriptPath.replace(/\/[^\/]*$/, "") + "/out";
var W = 960, H = 720, DPI = 120, FRAMES = 24;

var scene = new Scene();
scene.setCamera(W, H, DPI);
scene.fps = 24;
scene.setBgColor(255, 244, 214);  // warm kitchen background

// --- the chef, imported from SVG (one style per SVG colour) ---------------
var pal = new Palette();
var imp = new SvgImporter();
imp.dpi = DPI;
var chefImg = imp.load(svg, pal);
print("imported", imp.shapeCount, "shapes,", pal.styleCount, "styles");
var chef = scene.newLevel("Vector", "chef");
chef.setFrame(1, chefImg);
chef.setPalette(pal);

// --- a floor shadow, drawn with VectorBuilder ------------------------------
var shPal = new Palette();
var SHADOW = shPal.addColor(120, 90, 60, 110);
var vb = new VectorBuilder(shPal);
vb.setPixelSpace(W, H, DPI);
vb.addPath("M330,690 A150,22 0 1 0 630,690 A150,22 0 1 0 330,690 Z", {fill: SHADOW});
var shadow = scene.newLevel("Vector", "shadow");
shadow.setFrame(1, vb.getImage());
shadow.setPalette(shPal);

// --- xsheet: shadow under the chef, both held for 24 frames ---------------
var hold = [];
for (var i = 0; i < FRAMES; i++) hold.push(1);
scene.setCells(0, 0, shadow, hold);
scene.setCells(0, 1, chef, hold);
scene.setColumnName(0, "shadow");
scene.setColumnName(1, "chef");

// --- animation: the chef hangs from pegbar 1, which hops twice ------------
scene.setParent(1, "peg1");
var hop = [ // frame, ypx, scaleX, scaleY, angle
  [0, -30, 1.06, 0.92, 0], [3, 10, 0.97, 1.04, -3], [6, 40, 1.0, 1.0, -4],
  [9, 10, 0.98, 1.03, -2], [12, -30, 1.06, 0.92, 0], [15, 10, 0.97, 1.04, 3],
  [18, 40, 1.0, 1.0, 4], [21, 10, 0.98, 1.03, 2], [23, -24, 1.05, 0.94, 0]];
hop.forEach(function (k) {
  scene.setKeyframe("peg1", k[0], {ypx: k[1], angle: k[4]}, "easeinout");
  scene.setKeyframe(1, k[0], {scaleX: 0.92 * k[2], scaleY: 0.92 * k[3]}, "easeinout");
  // the shadow shrinks while the chef is in the air
  var s = 1 - (k[1] + 30) / 200;
  scene.setKeyframe(0, k[0], {scaleX: s, scaleY: s}, "easeinout");
});
// slow drift to the right over the whole shot
scene.setKeyframe("peg1", 0, {xpx: -40});
scene.setKeyframe("peg1", 23, {xpx: 40});
scene.setKeyframe(0, 0, {xpx: -40});
scene.setKeyframe(0, 23, {xpx: 40});

scene.save(outDir + "/ratchef_anim.tnz");
var n = scene.render(outDir + "/ratchef_anim.png", {from: 0, to: FRAMES - 1});
print("rendered", n, "PNG frames to", outDir);
var m = scene.render(outDir + "/ratchef_anim.mp4");
print("rendered", m, "frames to", outDir + "/ratchef_anim.mp4");
