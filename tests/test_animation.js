// Pegbar / column keyframes, PNG sequence and MP4 render, Renderer binding.
run("lib.js");
var W = 320, H = 240, DPI = 120;
var scene = new Scene();
scene.setCamera(W, H, DPI);
scene.fps = 24;
scene.setBgColor("white");

var pal = new Palette();
var RED = pal.addColor(255, 0, 0);
var vb = new VectorBuilder(pal);
vb.setPixelSpace(W, H, DPI);
// a 40px red disc centered on the camera
vb.addPath("M180,120 A20,20 0 1 0 140,120 A20,20 0 1 0 180,120 Z", {fill: RED});
var level = scene.newLevel("Vector", "disc");
level.setFrame(1, vb.getImage());
level.setPalette(pal);
var fids = []; for (var i = 0; i < 12; i++) fids.push(1);
scene.setCells(0, 0, level, fids);
assertEq(scene.frameCount, 12, "frameCount");

// column 0 hangs from pegbar 1; the pegbar moves left->right, column scales
scene.setParent(0, "peg1");
assertEq(scene.setKeyframe("peg1", 0, {xpx: -100, ypx: 0}), 2, "keys set");
scene.setKeyframe("peg1", 11, {xpx: 100, ypx: 0});
scene.setKeyframe(0, 0, {scale: 1, angle: 0});
scene.setKeyframe(0, 11, {scale: 1.5, angle: 90}, "easeinout");
assertNear(scene.getValue("peg1", "x", 0) * DPI, -100, 1e-6, "x at 0");
assertNear(scene.getValue("peg1", "x", 11) * DPI, 100, 1e-6, "x at 11");
assertNear(scene.getValue("peg1", "x", 5.5) * DPI, 0, 1e-6, "linear midpoint");
assertNear(scene.getValue(0, "scale", 11), 1.5, 1e-9, "scale");
scene.setColumnName(0, "disc");
scene.setColumnOpacity(0, 255);

scene.setOutput(OUT + "/anim.png", {from: 0, to: 11, step: 1});
var o = scene.getOutput();
assertEq(o.to, 11, "output range");
scene.save(OUT + "/anim.tnz");
assertEq(scene.render(), 12, "12 frames rendered");

function redCentroid(img) {
  var sx = 0, n = 0;
  for (var y = 0; y < H; y += 4) for (var x = 0; x < W; x += 2) {
    var c = img.pixel(x, y);
    if (c.r > 200 && c.g < 80) { sx += x; n++; }
  }
  return {x: n ? sx / n : -1, n: n};
}
var f1 = redCentroid(new Image(OUT + "/anim.0001.png"));
var f12 = redCentroid(new Image(OUT + "/anim.0012.png"));
print("centroid frame1", f1.x, "frame12", f12.x, "area", f1.n, f12.n);
assertNear(f1.x, 60, 3, "frame 1 at x=60");
assertNear(f12.x, 260, 3, "frame 12 at x=260");
assert(f12.n > f1.n * 1.8, "scaled up");

// MP4 through OpenToonz's ffmpeg writer
var nmp4 = scene.render(OUT + "/anim.mp4");
assertEq(nmp4, 12, "mp4 frames");

// legacy Renderer binding: renders to an in-memory level
var r = new Renderer();
var out = r.renderFrame(scene, 0);
assertEq(out.width, W, "Renderer.renderFrame width");
// the saved scene is self-contained: reload it and render the last frame
var s2 = new Scene(OUT + "/anim.tnz");
assertEq(s2.frameCount, 12, "reloaded frameCount");
assertNear(s2.getValue("peg1", "x", 11) * DPI, 100, 1e-3, "reloaded keyframe");
assertEq(s2.render(OUT + "/reload.png", {from: 11, to: 11}), 1, "reloaded render");
var f = redCentroid(new Image(OUT + "/reload.0012.png"));
assertNear(f.x, 260, 3, "reloaded scene renders the same");
print("animation OK");
