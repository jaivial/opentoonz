// VectorBuilder: strokes from points, cubic Beziers, SVG paths, region fills,
// save .pli/.tnz, headless render and pixel checks.
run("lib.js");
var scene = new Scene();
scene.setCamera(320, 240, 120);
var cam = scene.getCamera();
assertEq(cam.width, 320, "camera width");
assertNear(cam.dpi, 120, 1e-6, "camera dpi");

var pal = new Palette();
var RED = pal.addColor(255, 0, 0), BLUE = pal.addColor(0, 0, 255),
    GREEN = pal.addColor(0, 160, 0), BLACK = 1;

var vb = new VectorBuilder(pal);
vb.setPixelSpace(320, 240, 120);          // camera pixels, y down

// 1. closed stroke from points (circle, r=40 at 80,80), black outline 3px
var pts = [];
for (var i = 0; i < 24; i++) {
  var a = 2 * Math.PI * i / 24;
  pts.push({x: 80 + 40 * Math.cos(a), y: 80 + 40 * Math.sin(a), thickness: 3});
}
var si = vb.addStroke(pts, {closed: true, style: BLACK});
assert(si >= 0, "addStroke index");
// 2. cubic Bezier square-ish blob at (240,80), closed
var sq = [200,50, 220,40, 260,40, 280,50,  290,70, 290,100, 280,110,
          260,120, 220,120, 200,110, 190,100, 190,70, 200,50];
vb.addBezier(sq, {closed: true, style: BLACK, thickness: 2});
// 3. open polyline that does not enclose anything
vb.addStroke([{x: 20, y: 220}, {x: 300, y: 220}], {style: BLUE, thickness: 4});
assertEq(vb.strokeCount, 3, "strokeCount");

// fills (same core as the fill tool)
vb.computeRegions();
assert(vb.regionCount >= 2, "regions computed: " + vb.regionCount);
assertEq(vb.fill(80, 80, RED), 0, "fill circle returns previous style 0");
vb.fill(240, 80, BLUE);
assertEq(vb.regionStyleAt(80, 80), RED, "circle region style");
assertEq(vb.regionStyleAt(240, 80), BLUE, "blob region style");
assertEq(vb.regionStyleAt(160, 200), -1, "no region outside");

// 4. SVG path with a hole (even-odd ring), filled green, no outline
vb.addPath("M120,140 L200,140 L200,200 L120,200 Z M145,155 L175,155 L175,185 L145,185 Z",
           {fill: GREEN, fillRule: "evenodd"});
assertEq(vb.regionStyleAt(130, 150), GREEN, "ring filled");
assertEq(vb.regionStyleAt(160, 170), 0, "hole not filled");

var img = vb.getImage();
assertEq(img.type, "Vector", "image type");
img.save(OUT + "/vector.pli");
var back = new Image(OUT + "/vector.pli");
assertEq(back.strokeCount, img.strokeCount, "pli round trip strokes");

var level = scene.newLevel("Vector", "shapes");
level.setFrame(1, img);
level.setPalette(pal);
scene.setCell(0, 0, level, 1);
scene.fps = 12;
assertEq(scene.fps, 12, "fps");
scene.setBgColor(255, 255, 255, 255);
scene.save(OUT + "/vector.tnz");
var n = scene.render(OUT + "/vector.png");
assertEq(n, 1, "rendered frames");
var r = new Image(OUT + "/vector.0001.png");
assertEq(r.width, 320, "render width");
function px(x, y) { var c = r.pixel(x, y); return [c.r, c.g, c.b]; }
var c1 = px(80, 80), c2 = px(240, 80), c3 = px(130, 150), c4 = px(160, 170), c5 = px(80, 41), c6 = px(160, 220);
print("pixels circle", c1, "blob", c2, "ring", c3, "hole", c4, "outline", c5, "line", c6);
assert(c1[0] > 200 && c1[1] < 50 && c1[2] < 50, "circle rendered red");
assert(c2[2] > 200 && c2[0] < 50, "blob rendered blue");
assert(c3[1] > 120 && c3[0] < 50, "ring rendered green");
assert(c4[0] > 200 && c4[1] > 200 && c4[2] > 200, "hole is background");
assert(c5[0] < 80 && c5[1] < 80, "circle outline black");
assert(c6[2] > 150 && c6[0] < 100, "blue line");
print("vector OK");
