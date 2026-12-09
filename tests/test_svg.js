// SvgImporter: import the traced rat chef SVG, render it headless at 1:1.
// usage: toonzscript test_svg.js [file.svg]
run("lib.js");
var src = args.length ? args[0] : "/home/" + "jaime/ratchef/out3/it3.svg";
var DPI = 120;
var imp = new SvgImporter();
imp.dpi = DPI;
var pal = new Palette();
var img = imp.load(src, pal);
print("imported", imp.shapeCount, "shapes,", img.strokeCount, "strokes,",
      img.regionCount, "regions,", pal.styleCount, "styles; size", imp.width, "x", imp.height);
assert(imp.shapeCount > 0, "shapes imported");
assert(img.regionCount > 0, "regions");

// inline SVG with every supported element + even-odd hole
var t = new SvgImporter(); t.dpi = DPI;
var p2 = new Palette();
var img2 = t.parse('<svg width="100" height="100" viewBox="0 0 200 200">' +
  '<g transform="translate(10,10)" style="fill:#00ff00">' +
  '<rect x="0" y="0" width="80" height="80"/><circle cx="140" cy="40" r="30" fill="blue"/></g>' +
  '<path fill-rule="evenodd" fill="rgb(255,0,0)" d="M20 120h80v60h-80z M40 140h40v20h-40z"/>' +
  '<polygon points="120,120 180,120 150,180" fill="black" stroke="red" stroke-width="4"/>' +
  '<ellipse cx="0" cy="0" rx="5" ry="5" fill="none" stroke="none"/></svg>', p2);
assertEq(t.shapeCount, 4, "inline shapes (invisible ellipse skipped)");
assertEq(p2.styleCount >= 5, true, "colours added");

var scene = new Scene();
scene.setCamera(Math.round(imp.width), Math.round(imp.height), DPI);
scene.setBgColor(255, 255, 255, 255);
var level = scene.newLevel("Vector", "svg");
level.setFrame(1, img);
level.setPalette(pal);
scene.setCell(0, 0, level, 1);
scene.save(OUT + "/svg.tnz");
assertEq(scene.render(OUT + "/svg.png"), 1, "render");
print("svg OK");
