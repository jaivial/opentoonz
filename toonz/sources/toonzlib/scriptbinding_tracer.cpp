#include "toonz/scriptbinding_tracer.h"
#include "toonz/scriptbinding_image.h"
#include "toonz/scriptbinding_palette.h"
#include "toonz/scriptbinding_files.h"
#include "beziertracer.h"
#include "scriptshapes.h"

#include "trasterimage.h"
#include "tvectorimage.h"
#include "tpalette.h"
#include "timage_io.h"
#include "tpixelutils.h"

#include <QElapsedTimer>
#include <QFile>
#include <QScriptValueIterator>

namespace TScriptBinding {

BezierTracer::BezierTracer() {}
BezierTracer::~BezierTracer() {}

QScriptValue BezierTracer::ctor(QScriptContext *context,
                                QScriptEngine *engine) {
  QScriptValue obj = create(engine, new BezierTracer());
  if (context->argumentCount() == 1 && context->argument(0).isObject()) {
    QScriptValueIterator it(context->argument(0));
    while (it.hasNext()) {
      it.next();
      obj.setProperty(it.name(), it.value());
    }
  }
  return obj;
}

QScriptValue BezierTracer::toString() {
  return QString("BezierTracer(k=%1, alphamax=%2, smoothness=%3, tolerance=%4, "
                 "turdsize=%5)")
      .arg(m_k)
      .arg(m_alphamax)
      .arg(m_smoothness)
      .arg(m_tolerance)
      .arg(m_turdsize);
}

QScriptValue BezierTracer::trace(const QScriptValue &imageArg,
                                 const QScriptValue &a1,
                                 const QScriptValue &a2) {
  QElapsedTimer timer;
  timer.start();
  // arguments: (image, [palette], [options]) in any order after the image
  QScriptValue opt;
  Palette *palArg = 0;
  for (const QScriptValue &a : {a1, a2}) {
    if (!a.isValid() || a.isUndefined() || a.isNull()) continue;
    if (Palette *p = qscriptvalue_cast<Palette *>(a))
      palArg = p;
    else if (a.isObject())
      opt = a;
  }
  if (opt.isObject() && !palArg)
    palArg = qscriptvalue_cast<Palette *>(opt.property("palette"));

  TImageP img;
  if (Image *im = qscriptvalue_cast<Image *>(imageArg))
    img = im->getImg();
  else {
    TFilePath fp;
    QScriptValue err = checkFilePath(context(), imageArg, fp);
    if (err.isError()) return err;
    try {
      TImageReader::load(fp, img);
    } catch (...) {
    }
    if (!img)
      return context()->throwError(
          tr("Can't load image %1").arg(imageArg.toString()));
  }
  TRasterImageP ri = img;
  if (!ri || !ri->getRaster())
    return context()->throwError(tr("BezierTracer needs a raster image"));

  ::BezierTracer::Params prm;
  auto num = [&](const char *name, double def) {
    if (opt.isObject() && opt.property(name).isNumber())
      return opt.property(name).toNumber();
    return def;
  };
  prm.k          = (int)num("k", m_k);
  double alpha   = num("alphamax", m_alphamax);
  // alphamax (potrace-like, 0..1.33): higher = smoother, fewer corners
  prm.cornerAngle = num("cornerAngle", 40 + 60 * alpha);
  prm.smoothness  = num("smoothness", m_smoothness);
  prm.tolerance   = std::max(0.05, num("tolerance", m_tolerance));
  prm.turdsize    = (int)num("turdsize", m_turdsize);
  prm.cornerWindow = (int)num("cornerWindow", prm.cornerWindow);
  double bg       = num("background", m_background);
  prm.useBackground = bg >= 0;
  prm.background    = bg;
  double dpi        = num("dpi", m_dpi);
  if (opt.isObject() && opt.property("thresholds").isArray()) {
    QScriptValue th = opt.property("thresholds");
    for (int i = 0; i < th.property("length").toInt32(); ++i)
      prm.thresholds.push_back(th.property(i).toNumber());
  }
  if (prm.k < 1 || prm.k > 64)
    return context()->throwError(tr("k must be in 1..64"));

  // raster -> top-down premultiplied 32 bit pixels
  TRasterP ras = ri->getRaster();
  int W = ras->getLx(), H = ras->getLy();
  std::vector<TPixel32> px(W * H);
  TRaster32P r32 = ras;
  TRaster64P r64 = ras;
  TRasterGR8P g8 = ras;
  ras->lock();
  for (int y = 0; y < H; ++y) {
    int ry = H - 1 - y;
    for (int x = 0; x < W; ++x) {
      TPixel32 c;
      if (r32)
        c = r32->pixels(ry)[x];
      else if (r64)
        c = toPixel32(r64->pixels(ry)[x]);
      else if (g8) {
        int v = g8->pixels(ry)[x].value;
        c     = TPixel32(v, v, v);
      } else {
        ras->unlock();
        return context()->throwError(tr("Unsupported raster format"));
      }
      px[y * W + x] = c;
    }
  }
  ras->unlock();

  ::BezierTracer::Result res;
  ::BezierTracer::trace(px, W, H, prm, res);

  TPaletteP palette = palArg ? palArg->getPalette() : new TPalette();
  QScriptValue colors =
      opt.isObject() ? opt.property("colors") : QScriptValue();
  std::vector<ScriptShapes::Shape> shapes;
  ScriptShapes::Xform xf = ScriptShapes::Xform::pixelSpace(W, H, dpi);
  QScriptValue levels    = engine()->newArray();
  int totalCurves = 0, totalPaths = 0;
  for (int l = 0; l < (int)res.levels.size(); ++l) {
    ::BezierTracer::Level &lv = res.levels[l];
    TPixel32 c              = lv.color;
    if (colors.isArray() && l < colors.property("length").toInt32()) {
      QString err;
      if (!parseColorArgs(colors.property(l), QScriptValue(), QScriptValue(),
                          QScriptValue(), c, err))
        return context()->throwError(err);
    }
    int styleId = findOrAddStyle(palette.getPointer(), c);
    ScriptShapes::Shape shape;
    shape.paths     = lv.paths;
    shape.fillStyle = styleId;
    shape.evenOdd   = true;
    // Stacked levels share boundary pieces; OpenToonz' region computation
    // breaks on exactly coincident strokes of different groups, so every
    // level is shifted by a different, invisible amount (0.02 px per level).
    ScriptShapes::Xform jitter;
    jitter.e = jitter.f = 0.02 * l;
    ScriptShapes::transformSubPaths(shape.paths, xf * jitter);
    ScriptShapes::splitIslands(shape, shapes);

    QScriptValue o = engine()->newObject();
    o.setProperty("lum", lv.lum);
    QScriptValue co = engine()->newObject();
    co.setProperty("r", c.r), co.setProperty("g", c.g),
        co.setProperty("b", c.b);
    o.setProperty("color", co);
    o.setProperty("styleId", styleId);
    o.setProperty("paths", (int)lv.paths.size());
    o.setProperty("curves", lv.curveCount);
    o.setProperty("pixels", lv.pixelCount);
    levels.setProperty(l, o);
    totalCurves += lv.curveCount;
    totalPaths += (int)lv.paths.size();
  }
  // SVG export of the traced curves
  {
    QString svg = QString("<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%1\" "
                          "height=\"%2\" viewBox=\"0 0 %1 %2\">\n")
                      .arg(W)
                      .arg(H);
    for (int l = 0; l < (int)res.levels.size(); ++l) {
      const ::BezierTracer::Level &lv = res.levels[l];
      if (lv.paths.empty()) continue;
      TPixel32 c = lv.color;
      if (colors.isArray() && l < colors.property("length").toInt32()) {
        QString err;
        parseColorArgs(colors.property(l), QScriptValue(), QScriptValue(),
                       QScriptValue(), c, err);
      }
      QString d;
      for (const ScriptShapes::SubPath &sp : lv.paths) {
        d += QString("M%1,%2").arg(sp.pts[0].x, 0, 'f', 2).arg(sp.pts[0].y, 0, 'f', 2);
        for (size_t i = 1; i + 2 < sp.pts.size(); i += 3)
          d += QString("C%1,%2 %3,%4 %5,%6")
                   .arg(sp.pts[i].x, 0, 'f', 2).arg(sp.pts[i].y, 0, 'f', 2)
                   .arg(sp.pts[i + 1].x, 0, 'f', 2).arg(sp.pts[i + 1].y, 0, 'f', 2)
                   .arg(sp.pts[i + 2].x, 0, 'f', 2).arg(sp.pts[i + 2].y, 0, 'f', 2);
        d += "Z";
      }
      svg += QString("<path fill=\"rgb(%1,%2,%3)\" fill-rule=\"evenodd\" d=\"%4\"/>\n")
                 .arg(c.r).arg(c.g).arg(c.b).arg(d);
    }
    m_svg = svg + "</svg>\n";
  }

  TVectorImageP vi = new TVectorImage();
  vi->setPalette(palette.getPointer());
  ScriptShapes::addShapes(vi.getPointer(), shapes, 0.01 * xf.scale());

  m_info = engine()->newObject();
  m_info.setProperty("width", W);
  m_info.setProperty("height", H);
  m_info.setProperty("levels", levels);
  m_info.setProperty("curves", totalCurves);
  m_info.setProperty("paths", totalPaths);
  m_info.setProperty("strokes", (int)vi->getStrokeCount());
  m_info.setProperty("millis", (int)timer.elapsed());
  return create(engine(), new Image(vi.getPointer()));
}

QScriptValue BezierTracer::saveSvg(const QScriptValue &pathArg) {
  if (m_svg.isEmpty()) return context()->throwError(tr("Nothing traced yet"));
  TFilePath fp;
  QScriptValue err = checkFilePath(context(), pathArg, fp);
  if (err.isError()) return err;
  QFile f(fp.getQString());
  if (!f.open(QIODevice::WriteOnly))
    return context()->throwError(tr("Can't write %1").arg(fp.getQString()));
  f.write(m_svg.toUtf8());
  return context()->thisObject();
}

}  // namespace TScriptBinding
