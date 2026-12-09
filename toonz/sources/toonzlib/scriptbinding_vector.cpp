#include "toonz/scriptbinding_vector.h"
#include "toonz/scriptbinding_palette.h"
#include "toonz/scriptbinding_image.h"
#include "scriptshapes.h"

#include "tstroke.h"
#include "tregion.h"
#include "tpalette.h"

#include <QColor>

namespace TScriptBinding {

using namespace ScriptShapes;

namespace {

bool getXY(const QScriptValue &v, double &x, double &y, double *t = 0) {
  if (v.isArray()) {
    x = v.property(0).toNumber();
    y = v.property(1).toNumber();
    if (t && v.property("length").toInt32() > 2) *t = v.property(2).toNumber();
  } else if (v.isObject()) {
    x = v.property("x").toNumber();
    y = v.property("y").toNumber();
    if (t) {
      QScriptValue th = v.property("thickness");
      if (!th.isNumber()) th = v.property("t");
      if (th.isNumber()) *t = th.toNumber();
    }
  } else
    return false;
  return std::isfinite(x) && std::isfinite(y);
}

double optNumber(const QScriptValue &opt, const char *name, double def) {
  if (!opt.isObject()) return def;
  QScriptValue v = opt.property(name);
  return v.isNumber() ? v.toNumber() : def;
}

bool optBool(const QScriptValue &opt, const char *name, bool def) {
  if (!opt.isObject()) return def;
  QScriptValue v = opt.property(name);
  return v.isBool() ? v.toBool() : def;
}

//! a style option may be an id or a colour ("#ff0000", [r,g,b]); colours
//! are looked up / added in the palette
int optStyle(const QScriptValue &opt, const char *name, int def,
             TPalette *palette) {
  if (!opt.isObject()) return def;
  QScriptValue v = opt.property(name);
  if (v.isNumber()) return v.toInt32();
  if (v.isString() || v.isArray() || (v.isObject() && !v.isNull())) {
    TPixel32 c;
    QString err;
    if (v.isString() && v.toString() == "none") return 0;
    if (!parseColorArgs(v, QScriptValue(), QScriptValue(), QScriptValue(), c,
                        err) ||
        !palette)
      return def;
    for (int i = 1; i < palette->getStyleCount(); ++i)
      if (palette->getStylePage(i) &&
          palette->getStyle(i)->getMainColor() == c)
        return i;
    TPalette::Page *page = palette->getPage(0);
    if (!page) page = palette->addPage(L"colors");
    return page->getStyleId(page->addStyle(c));
  }
  return def;
}

}  // namespace

VectorBuilder::VectorBuilder() : m_vi(new TVectorImage()) {
  m_vi->setPalette(new TPalette());
  resetTransform();
}

VectorBuilder::~VectorBuilder() {}

QScriptValue VectorBuilder::ctor(QScriptContext *context,
                                 QScriptEngine *engine) {
  VectorBuilder *vb = new VectorBuilder();
  if (context->argumentCount() >= 1) {
    QScriptValue a = context->argument(0);
    if (Image *img = qscriptvalue_cast<Image *>(a)) {
      TVectorImageP vi = img->getImg();
      if (!vi) {
        delete vb;
        return context->throwError("VectorBuilder: the image is not a vector image");
      }
      vb->m_vi = vi;
      if (!vi->getPalette()) vi->setPalette(new TPalette());
    } else if (Palette *p = qscriptvalue_cast<Palette *>(a)) {
      vb->m_vi->setPalette(p->getPalette());
    }
  }
  return create(engine, vb);
}

QScriptValue VectorBuilder::toString() {
  return QString("VectorBuilder(%1 strokes, %2 regions)")
      .arg(getStrokeCount())
      .arg(getRegionCount());
}

int VectorBuilder::getStrokeCount() const { return m_vi->getStrokeCount(); }
int VectorBuilder::getRegionCount() const { return m_vi->getRegionCount(); }

TPointD VectorBuilder::map(double x, double y) const {
  return TPointD(m_xf[0] * x + m_xf[2] * y + m_xf[4],
                 m_xf[1] * x + m_xf[3] * y + m_xf[5]);
}

double VectorBuilder::mapScale() const {
  return std::sqrt(std::fabs(m_xf[0] * m_xf[3] - m_xf[1] * m_xf[2]));
}

QScriptValue VectorBuilder::setPalette(const QScriptValue &paletteArg) {
  Palette *p = 0;
  QScriptValue err = checkPalette(context(), paletteArg, p);
  if (err.isError()) return err;
  m_vi->setPalette(p->getPalette());
  return context()->thisObject();
}

QScriptValue VectorBuilder::getPalette() {
  return create(engine(), new Palette(m_vi->getPalette()));
}

QScriptValue VectorBuilder::setPixelSpace(double width, double height,
                                          double dpi) {
  Xform x = Xform::pixelSpace(width, height, dpi);
  m_xf[0] = x.a, m_xf[1] = x.b, m_xf[2] = x.c, m_xf[3] = x.d, m_xf[4] = x.e,
  m_xf[5] = x.f;
  return context() ? context()->thisObject() : QScriptValue();
}

QScriptValue VectorBuilder::resetTransform() {
  m_xf[0] = 1, m_xf[1] = 0, m_xf[2] = 0, m_xf[3] = 1, m_xf[4] = 0, m_xf[5] = 0;
  return context() ? context()->thisObject() : QScriptValue();
}

QScriptValue VectorBuilder::addStroke(const QScriptValue &pointsArg,
                                      const QScriptValue &opt) {
  if (!pointsArg.isArray())
    return context()->throwError("addStroke: expected an array of points");
  double defThick = optNumber(opt, "thickness", 1.0);
  int n           = pointsArg.property("length").toInt32();
  std::vector<TThickPoint> pts;
  for (int i = 0; i < n; ++i) {
    double x, y, t = defThick;
    if (!getXY(pointsArg.property(i), x, y, &t))
      return context()->throwError(
          tr("addStroke: bad point at index %1").arg(i));
    pts.push_back(TThickPoint(map(x, y), 0.5 * t * mapScale()));
  }
  if (pts.size() < 2)
    return context()->throwError("addStroke: need at least 2 points");
  bool closed = optBool(opt, "closed", false);
  if (closed && !(pts.front() == pts.back())) pts.push_back(pts.front());
  if (pts.size() == 2) pts.insert(pts.begin() + 1, 0.5 * (pts[0] + pts[1]));
  TStroke *s = TStroke::interpolate(pts, optNumber(opt, "error", 0.1),
                                    optBool(opt, "corners", true));
  if (!s) return context()->throwError("addStroke: interpolation failed");
  s->setSelfLoop(closed);
  s->setStyle(optStyle(opt, "style", 1, m_vi->getPalette()));
  int idx = m_vi->addStroke(s);
  if (idx < 0) delete s;
  return idx;
}

QScriptValue VectorBuilder::addBezier(const QScriptValue &pointsArg,
                                      const QScriptValue &opt) {
  if (!pointsArg.isArray())
    return context()->throwError("addBezier: expected an array");
  int n = pointsArg.property("length").toInt32();
  SubPath sp;
  sp.closed = optBool(opt, "closed", false);
  if (n > 0 && pointsArg.property(0).isNumber()) {
    for (int i = 0; i + 1 < n; i += 2)
      sp.pts.push_back(map(pointsArg.property(i).toNumber(),
                           pointsArg.property(i + 1).toNumber()));
  } else {
    for (int i = 0; i < n; ++i) {
      double x, y;
      if (!getXY(pointsArg.property(i), x, y))
        return context()->throwError(
            tr("addBezier: bad point at index %1").arg(i));
      sp.pts.push_back(map(x, y));
    }
  }
  if (sp.pts.size() < 4 || (sp.pts.size() - 1) % 3 != 0)
    return context()->throwError(
        "addBezier: need 3n+1 points (p0,c1,c2,p1,c1,c2,p2,...)");
  double thick = 0.5 * optNumber(opt, "thickness", 1.0) * mapScale();
  TStroke *s   = makeStroke(sp, thick, optNumber(opt, "tolerance", 0.01));
  if (!s) return context()->throwError("addBezier: empty curve");
  s->setStyle(optStyle(opt, "style", 1, m_vi->getPalette()));
  int idx = m_vi->addStroke(s);
  if (idx < 0) delete s;
  return idx;
}

QScriptValue VectorBuilder::addPath(const QString &d, const QScriptValue &opt) {
  Shape shape;
  std::string err;
  if (!parseSvgPath(d.toStdString(), shape.paths, err))
    return context()->throwError(
        QString("addPath: %1").arg(QString::fromStdString(err)));
  for (SubPath &sp : shape.paths)
    for (TPointD &p : sp.pts) p = map(p.x, p.y);
  TPalette *plt     = m_vi->getPalette();
  shape.fillStyle   = optStyle(opt, "fill", 0, plt);
  shape.strokeStyle = optStyle(opt, "stroke", 0, plt);
  shape.strokeWidth = optNumber(opt, "strokeWidth", 1.0) * mapScale();
  QScriptValue fr   = opt.isObject() ? opt.property("fillRule") : QScriptValue();
  shape.evenOdd     = !(fr.isString() && fr.toString() == "nonzero");
  std::vector<Shape> shapes(1, shape);
  return addShapes(m_vi.getPointer(), shapes,
                   optNumber(opt, "tolerance", 0.01));
}

QScriptValue VectorBuilder::computeRegions() {
  m_vi->validateRegions(false);
  m_vi->findRegions();
  return (int)m_vi->getRegionCount();
}

QScriptValue VectorBuilder::fill(double x, double y, int styleId,
                                 bool onlyEmpty) {
  m_vi->findRegions();
  return m_vi->fill(map(x, y), styleId, onlyEmpty);
}

QScriptValue VectorBuilder::fillStroke(double x, double y, int styleId) {
  return m_vi->fillStrokes(map(x, y), styleId);
}

QScriptValue VectorBuilder::fillAll(int styleId, bool onlyUnfilled) {
  m_vi->findRegions();
  int n = 0;
  std::function<void(TRegion *)> rec = [&](TRegion *r) {
    if (!onlyUnfilled || r->getStyle() == 0) {
      r->setStyle(styleId);
      ++n;
    }
    for (UINT i = 0; i < r->getSubregionCount(); ++i) rec(r->getSubregion(i));
  };
  for (UINT i = 0; i < m_vi->getRegionCount(); ++i) rec(m_vi->getRegion(i));
  return n;
}

QScriptValue VectorBuilder::setAutocloseTolerance(double tol) {
  m_vi->setAutocloseTolerance(tol);
  m_vi->validateRegions(false);
  return context()->thisObject();
}

QScriptValue VectorBuilder::regionStyleAt(double x, double y) {
  m_vi->findRegions();
  TRegion *r = m_vi->getRegion(map(x, y));
  return r ? r->getStyle() : -1;
}

QScriptValue VectorBuilder::getImage() {
  return create(engine(), new Image(m_vi.getPointer()));
}

QScriptValue VectorBuilder::clear() {
  TPalette *p = m_vi->getPalette();
  m_vi        = new TVectorImage();
  m_vi->setPalette(p);
  return context()->thisObject();
}

}  // namespace TScriptBinding
