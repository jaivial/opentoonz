#include "toonz/scriptbinding_svg.h"
#include "toonz/scriptbinding_palette.h"
#include "toonz/scriptbinding_image.h"
#include "toonz/scriptbinding_files.h"
#include "scriptshapes.h"

#include "tvectorimage.h"
#include "tpalette.h"

#include <QColor>
#include <QFile>
#include <QRegularExpression>
#include <QXmlStreamReader>
#include <cmath>

namespace TScriptBinding {

using namespace ScriptShapes;

namespace {

struct Style {
  bool hasFill = true, hasStroke = false;
  QColor fill = Qt::black, stroke = Qt::black;
  double strokeWidth = 1, opacity = 1, fillOpacity = 1, strokeOpacity = 1;
  bool evenOdd = false;
  Xform xf;
};

bool parseColor(QString v, QColor &c, bool &none) {
  v    = v.trimmed();
  none = false;
  if (v == "none" || v == "transparent") {
    none = true;
    return true;
  }
  static QRegularExpression rgbRe(
      "^rgba?\\(\\s*([\\d.]+)(%?)\\s*[, ]\\s*([\\d.]+)(%?)\\s*[, ]\\s*([\\d.]+)"
      "(%?)\\s*(?:[,/]\\s*([\\d.]+)(%?))?\\s*\\)$");
  QRegularExpressionMatch m = rgbRe.match(v);
  if (m.hasMatch()) {
    auto comp = [&](int i) {
      double x = m.captured(i).toDouble();
      if (m.captured(i + 1) == "%") x *= 2.55;
      return std::max(0, std::min(255, (int)std::lround(x)));
    };
    int a = 255;
    if (!m.captured(7).isEmpty()) {
      double x = m.captured(7).toDouble();
      a = m.captured(8) == "%" ? (int)std::lround(x * 2.55)
                                : (x <= 1 ? (int)std::lround(x * 255)
                                          : (int)std::lround(x));
    }
    c = QColor(comp(1), comp(3), comp(5), std::max(0, std::min(255, a)));
    return true;
  }
  if (v.startsWith("url(")) {  // gradients/patterns: not supported
    c = Qt::gray;
    return true;
  }
  QColor q(v);
  if (!q.isValid()) return false;
  c = q;
  return true;
}

double parseLength(const QString &s, double def = 0) {
  static QRegularExpression re("^\\s*([-+]?[\\d.]+(?:[eE][-+]?\\d+)?)");
  QRegularExpressionMatch m = re.match(s);
  if (!m.hasMatch()) return def;
  double v = m.captured(1).toDouble();
  if (s.contains("mm"))
    v *= 96 / 25.4;
  else if (s.contains("cm"))
    v *= 96 / 2.54;
  else if (s.contains("in"))
    v *= 96;
  else if (s.contains("pt"))
    v *= 96 / 72.0;
  return v;
}

std::vector<double> numbers(const QString &s) {
  std::vector<double> out;
  static QRegularExpression re("[-+]?(?:\\d+\\.?\\d*|\\.\\d+)(?:[eE][-+]?\\d+)?");
  auto it = re.globalMatch(s);
  while (it.hasNext()) out.push_back(it.next().captured(0).toDouble());
  return out;
}

Xform parseTransform(const QString &s) {
  Xform total;
  static QRegularExpression re("(\\w+)\\s*\\(([^)]*)\\)");
  auto it = re.globalMatch(s);
  while (it.hasNext()) {
    QRegularExpressionMatch m = it.next();
    QString name              = m.captured(1);
    std::vector<double> a     = numbers(m.captured(2));
    Xform t;
    if (name == "matrix" && a.size() >= 6) {
      t.a = a[0], t.b = a[1], t.c = a[2], t.d = a[3], t.e = a[4], t.f = a[5];
    } else if (name == "translate" && !a.empty()) {
      t.e = a[0];
      t.f = a.size() > 1 ? a[1] : 0;
    } else if (name == "scale" && !a.empty()) {
      t.a = a[0];
      t.d = a.size() > 1 ? a[1] : a[0];
    } else if (name == "rotate" && !a.empty()) {
      double r = a[0] * M_PI / 180, cs = cos(r), sn = sin(r);
      Xform rot;
      rot.a = cs, rot.b = sn, rot.c = -sn, rot.d = cs;
      if (a.size() >= 3) {
        Xform t1, t2;
        t1.e = a[1], t1.f = a[2];
        t2.e = -a[1], t2.f = -a[2];
        t = t1 * rot * t2;
      } else
        t = rot;
    } else if (name == "skewX" && !a.empty()) {
      t.c = tan(a[0] * M_PI / 180);
    } else if (name == "skewY" && !a.empty()) {
      t.b = tan(a[0] * M_PI / 180);
    }
    total = total * t;
  }
  return total;
}

void applyAttr(Style &st, const QString &name, const QString &value) {
  bool none;
  QColor c;
  if (name == "fill") {
    if (parseColor(value, c, none)) {
      st.hasFill = !none;
      if (!none) st.fill = c;
    }
  } else if (name == "stroke") {
    if (parseColor(value, c, none)) {
      st.hasStroke = !none;
      if (!none) st.stroke = c;
    }
  } else if (name == "stroke-width")
    st.strokeWidth = parseLength(value, 1);
  else if (name == "fill-rule")
    st.evenOdd = value.trimmed() == "evenodd";
  else if (name == "opacity")
    st.opacity *= value.toDouble();
  else if (name == "fill-opacity")
    st.fillOpacity = value.toDouble();
  else if (name == "stroke-opacity")
    st.strokeOpacity = value.toDouble();
}

void applyAttributes(Style &st, const QXmlStreamAttributes &attrs) {
  static const char *names[] = {"fill",         "stroke",       "stroke-width",
                                "fill-rule",    "opacity",      "fill-opacity",
                                "stroke-opacity"};
  for (const char *n : names)
    if (attrs.hasAttribute(n))
      applyAttr(st, n, attrs.value(n).toString());
  if (attrs.hasAttribute("style")) {
    for (const QString &decl : attrs.value("style").toString().split(';')) {
      int k = decl.indexOf(':');
      if (k > 0) applyAttr(st, decl.left(k).trimmed(), decl.mid(k + 1).trimmed());
    }
  }
}

SubPath polyline(const std::vector<double> &v, bool closed) {
  SubPath sp;
  sp.closed = closed;
  if (v.size() < 4) return sp;
  TPointD cur(v[0], v[1]);
  sp.pts.push_back(cur);
  auto lineTo = [&](const TPointD &q) {
    sp.pts.push_back(cur * (2.0 / 3) + q * (1.0 / 3));
    sp.pts.push_back(cur * (1.0 / 3) + q * (2.0 / 3));
    sp.pts.push_back(q);
    cur = q;
  };
  for (size_t i = 2; i + 1 < v.size(); i += 2) lineTo(TPointD(v[i], v[i + 1]));
  if (closed) lineTo(TPointD(v[0], v[1]));
  return sp;
}

SubPath ellipse(double cx, double cy, double rx, double ry) {
  const double k = 0.5522847498;
  SubPath sp;
  sp.closed = true;
  sp.pts    = {TPointD(cx + rx, cy),          TPointD(cx + rx, cy + k * ry),
            TPointD(cx + k * rx, cy + ry), TPointD(cx, cy + ry),
            TPointD(cx - k * rx, cy + ry), TPointD(cx - rx, cy + k * ry),
            TPointD(cx - rx, cy),          TPointD(cx - rx, cy - k * ry),
            TPointD(cx - k * rx, cy - ry), TPointD(cx, cy - ry),
            TPointD(cx + k * rx, cy - ry), TPointD(cx + rx, cy - k * ry),
            TPointD(cx + rx, cy)};
  return sp;
}

double attr(const QXmlStreamAttributes &a, const char *n, double def = 0) {
  return a.hasAttribute(n) ? parseLength(a.value(n).toString(), def) : def;
}

}  // namespace

SvgImporter::SvgImporter() {}
SvgImporter::~SvgImporter() {}

QScriptValue SvgImporter::ctor(QScriptContext *context, QScriptEngine *engine) {
  return create(engine, new SvgImporter());
}

QScriptValue SvgImporter::toString() {
  return QString("SvgImporter(dpi=%1)").arg(m_dpi);
}

QScriptValue SvgImporter::load(const QScriptValue &pathArg,
                               const QScriptValue &palette) {
  TFilePath fp;
  QScriptValue err = checkFilePath(context(), pathArg, fp);
  if (err.isError()) return err;
  QFile f(fp.getQString());
  if (!f.open(QIODevice::ReadOnly))
    return context()->throwError(tr("Can't read %1").arg(fp.getQString()));
  return doImport(f.readAll(), palette);
}

QScriptValue SvgImporter::parse(const QString &svg,
                                const QScriptValue &palette) {
  return doImport(svg.toUtf8(), palette);
}

QScriptValue SvgImporter::doImport(const QByteArray &data,
                                   const QScriptValue &paletteArg) {
  TPaletteP palette;
  if (paletteArg.isValid() && !paletteArg.isUndefined() &&
      !paletteArg.isNull()) {
    Palette *p       = 0;
    QScriptValue err = checkPalette(context(), paletteArg, p);
    if (err.isError()) return err;
    palette = p->getPalette();
  } else
    palette = new TPalette();

  std::vector<Shape> shapes;
  std::vector<Style> stack(1);
  QXmlStreamReader xml(data);
  bool rootSeen = false;
  QStringList warnings;
  int skipDepth = 0;  // inside <defs>, <clipPath>... (not rendered)

  while (!xml.atEnd()) {
    QXmlStreamReader::TokenType tok = xml.readNext();
    if (tok == QXmlStreamReader::EndElement) {
      if (skipDepth > 0) {
        --skipDepth;
        continue;
      }
      if (stack.size() > 1) stack.pop_back();
      continue;
    }
    if (tok != QXmlStreamReader::StartElement) continue;
    if (skipDepth > 0) {
      ++skipDepth;
      continue;
    }
    QString name                 = xml.name().toString();
    const QXmlStreamAttributes a = xml.attributes();
    if (name == "defs" || name == "clipPath" || name == "mask" ||
        name == "symbol" || name == "linearGradient" ||
        name == "radialGradient" || name == "pattern" || name == "style" ||
        name == "title" || name == "desc" || name == "metadata") {
      skipDepth = 1;
      continue;
    }
    Style st = stack.back();
    if (name == "svg" && !rootSeen) {
      rootSeen = true;
      std::vector<double> vb = numbers(a.value("viewBox").toString());
      m_width  = attr(a, "width", vb.size() == 4 ? vb[2] : 0);
      m_height = attr(a, "height", vb.size() == 4 ? vb[3] : 0);
      if (vb.size() == 4 && vb[2] > 0 && vb[3] > 0) {
        Xform v;
        v.a = m_width / vb[2], v.d = m_height / vb[3];
        v.e = -vb[0] * v.a, v.f = -vb[1] * v.d;
        st.xf = v;
      }
    }
    if (a.hasAttribute("transform"))
      st.xf = st.xf * parseTransform(a.value("transform").toString());
    applyAttributes(st, a);
    stack.push_back(st);

    Shape shape;
    if (name == "path") {
      std::string perr;
      if (!parseSvgPath(a.value("d").toString().toStdString(), shape.paths,
                        perr))
        warnings << QString("path: %1").arg(QString::fromStdString(perr));
    } else if (name == "rect") {
      double x = attr(a, "x"), y = attr(a, "y"), w = attr(a, "width"),
             h = attr(a, "height");
      if (w > 0 && h > 0)
        shape.paths.push_back(polyline({x, y, x + w, y, x + w, y + h, x, y + h}, true));
    } else if (name == "circle") {
      double r = attr(a, "r");
      if (r > 0) shape.paths.push_back(ellipse(attr(a, "cx"), attr(a, "cy"), r, r));
    } else if (name == "ellipse") {
      double rx = attr(a, "rx"), ry = attr(a, "ry");
      if (rx > 0 && ry > 0)
        shape.paths.push_back(ellipse(attr(a, "cx"), attr(a, "cy"), rx, ry));
    } else if (name == "line") {
      shape.paths.push_back(polyline(
          {attr(a, "x1"), attr(a, "y1"), attr(a, "x2"), attr(a, "y2")}, false));
      st.hasFill = false;
    } else if (name == "polyline" || name == "polygon") {
      shape.paths.push_back(
          polyline(numbers(a.value("points").toString()), name == "polygon"));
    } else
      continue;

    if (shape.paths.empty()) continue;
    transformSubPaths(shape.paths, st.xf);
    shape.evenOdd = st.evenOdd;
    if (st.hasFill) {
      QColor c = st.fill;
      int alpha = (int)std::lround(c.alpha() * st.opacity * st.fillOpacity);
      if (alpha > 0)
        shape.fillStyle = findOrAddStyle(
            palette.getPointer(), TPixel32(c.red(), c.green(), c.blue(), alpha));
    }
    if (st.hasStroke && st.strokeWidth > 0) {
      QColor c  = st.stroke;
      int alpha = (int)std::lround(c.alpha() * st.opacity * st.strokeOpacity);
      if (alpha > 0) {
        shape.strokeStyle = findOrAddStyle(
            palette.getPointer(), TPixel32(c.red(), c.green(), c.blue(), alpha));
        shape.strokeWidth = st.strokeWidth * st.xf.scale();
      }
    }
    // an open subpath with a fill is implicitly closed for the fill
    if (shape.fillStyle > 0 && shape.strokeStyle == 0)
      for (SubPath &sp : shape.paths) sp.closed = true;
    if (shape.fillStyle > 0 || shape.strokeStyle > 0)
      shapes.push_back(shape);
  }
  if (xml.hasError())
    return context()->throwError(
        tr("SVG parse error at line %1: %2")
            .arg(xml.lineNumber())
            .arg(xml.errorString()));
  for (const QString &w : warnings) warning(w);

  // SVG px -> OpenToonz units, picture centered on the origin
  Xform px = Xform::pixelSpace(m_width, m_height, m_dpi);
  for (Shape &s : shapes) {
    transformSubPaths(s.paths, px);
    s.strokeWidth *= px.scale();
  }
  TVectorImageP vi = new TVectorImage();
  vi->setPalette(palette.getPointer());
  addShapes(vi.getPointer(), shapes, m_tolerance);
  m_shapeCount = (int)shapes.size();
  return create(engine(), new Image(vi.getPointer()));
}

}  // namespace TScriptBinding
