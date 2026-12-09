#include "scriptshapes.h"

#include "tvectorimage.h"
#include "tstroke.h"
#include "tregion.h"
#include "tcurves.h"
#include "toonz/stage.h"

#include <cmath>
#include <map>
#include <set>

namespace ScriptShapes {

Xform Xform::operator*(const Xform &o) const {
  Xform r;
  r.a = a * o.a + c * o.b;
  r.b = b * o.a + d * o.b;
  r.c = a * o.c + c * o.d;
  r.d = b * o.c + d * o.d;
  r.e = a * o.e + c * o.f + e;
  r.f = b * o.e + d * o.f + f;
  return r;
}

double Xform::scale() const { return std::sqrt(std::fabs(a * d - b * c)); }

Xform Xform::pixelSpace(double width, double height, double dpi) {
  double k = Stage::inch / (dpi > 0 ? dpi : Stage::standardDpi);
  Xform x;
  x.a = k;
  x.d = -k;
  x.e = -0.5 * width * k;
  x.f = 0.5 * height * k;
  return x;
}

namespace {

typedef std::vector<TPointD> Poly;

void flatten(const SubPath &sp, Poly &out) {
  const std::vector<TPointD> &p = sp.pts;
  if (p.empty()) return;
  out.push_back(p[0]);
  for (size_t i = 0; i + 3 < p.size(); i += 3) {
    const TPointD &a = p[i], &b = p[i + 1], &c = p[i + 2], &d = p[i + 3];
    bool straight = norm2(b - (a * (2.0 / 3) + d * (1.0 / 3))) < 1e-12 &&
                    norm2(c - (a * (1.0 / 3) + d * (2.0 / 3))) < 1e-12;
    int n = straight ? 1 : 12;
    for (int k = 1; k <= n; ++k) {
      double t = (double)k / n, u = 1 - t;
      out.push_back(a * (u * u * u) + b * (3 * u * u * t) + c * (3 * u * t * t) +
                    d * (t * t * t));
    }
  }
}

struct FlatShape {
  std::vector<Poly> polys;
  TRectD bbox;
  bool evenOdd;
  void build(const Shape &s) {
    evenOdd = s.evenOdd;
    bbox    = TRectD();
    bool first = true;
    for (const SubPath &sp : s.paths) {
      polys.emplace_back();
      flatten(sp, polys.back());
      for (const TPointD &q : polys.back()) {
        if (first) {
          bbox  = TRectD(q.x, q.y, q.x, q.y);
          first = false;
        } else {
          bbox.x0 = std::min(bbox.x0, q.x), bbox.y0 = std::min(bbox.y0, q.y);
          bbox.x1 = std::max(bbox.x1, q.x), bbox.y1 = std::max(bbox.y1, q.y);
        }
      }
    }
  }
  bool contains(const TPointD &p) const {
    if (p.x < bbox.x0 || p.x > bbox.x1 || p.y < bbox.y0 || p.y > bbox.y1)
      return false;
    int winding = 0, crossings = 0;
    for (const Poly &poly : polys) {
      size_t n = poly.size();
      if (n < 3) continue;
      for (size_t i = 0, j = n - 1; i < n; j = i++) {
        const TPointD &a = poly[j], &b = poly[i];
        if ((a.y <= p.y) != (b.y <= p.y)) {
          double x = a.x + (p.y - a.y) * (b.x - a.x) / (b.y - a.y);
          if (x > p.x) {
            ++crossings;
            winding += (b.y > a.y) ? 1 : -1;
          }
        }
      }
    }
    return evenOdd ? (crossings & 1) : (winding != 0);
  }
};

bool nearlyEqual(const TPointD &a, const TPointD &b) {
  return std::fabs(a.x - b.x) < 1e-6 && std::fabs(a.y - b.y) < 1e-6;
}

void assignRegion(TRegion *r, const std::map<TStroke *, int> &owner,
                  const std::vector<FlatShape> &flat,
                  const std::vector<Shape> &shapes) {
  int shapeIndex = -1;
  for (UINT e = 0; e < r->getEdgeCount() && shapeIndex < 0; ++e) {
    TEdge *edge = r->getEdge(e);
    if (!edge || !edge->m_s) continue;
    auto it = owner.find(edge->m_s);
    if (it != owner.end()) shapeIndex = it->second;
  }
  if (shapeIndex >= 0) {
    TPointD p;
    int style = 0;
    if (r->getInternalPoint(p) && flat[shapeIndex].contains(p))
      style = shapes[shapeIndex].fillStyle;
    r->setStyle(style);
  }
  for (UINT i = 0; i < r->getSubregionCount(); ++i)
    assignRegion(r->getSubregion(i), owner, flat, shapes);
}

}  // namespace

TStroke *makeStroke(const SubPath &sp, double thick, double tolerance) {
  const std::vector<TPointD> &p = sp.pts;
  if (p.size() < 4) return 0;
  std::vector<TThickPoint> points;
  points.push_back(TThickPoint(p[0], thick));
  TThickPoint p0 = points.back();
  for (size_t i = 0; i + 3 < p.size(); i += 3) {
    TThickPoint c1(p[i + 1], thick), c2(p[i + 2], thick), p3(p[i + 3], thick);
    if (nearlyEqual(p0, p3) && nearlyEqual(p0, c1) && nearlyEqual(p0, c2))
      continue;
    std::vector<TThickQuadratic *> chunks;
    computeQuadraticsFromCubic(p0, c1, c2, p3, tolerance, chunks);
    for (TThickQuadratic *q : chunks) {
      points.push_back(q->getP1());
      points.push_back(q->getP2());
      delete q;
    }
    if (!chunks.empty()) p0 = points.back();
  }
  if (points.size() < 3) return 0;
  if (sp.closed && !nearlyEqual(points.back(), points.front())) {
    points.push_back(0.5 * (points.back() + points.front()));
    points.push_back(points.front());
  }
  for (TThickPoint &q : points) q.thick = thick;
  TStroke *s = new TStroke(points);
  s->setSelfLoop(sp.closed);
  return s;
}

bool shapeContains(const Shape &shape, const TPointD &p) {
  FlatShape f;
  f.build(shape);
  return f.contains(p);
}

int addShapes(TVectorImage *vi, const std::vector<Shape> &shapes,
              double tolerance) {
  std::map<TStroke *, int> owner;
  std::vector<FlatShape> flat(shapes.size());
  int added = 0;
  for (size_t si = 0; si < shapes.size(); ++si) {
    const Shape &shape = shapes[si];
    int start          = vi->getStrokeCount();
    int count          = 0;
    int style = shape.strokeStyle > 0 ? shape.strokeStyle : shape.fillStyle;
    double thick = shape.strokeStyle > 0 ? 0.5 * shape.strokeWidth : 0.0;
    for (const SubPath &sp : shape.paths) {
      TStroke *s = makeStroke(sp, thick, tolerance);
      if (!s) continue;
      s->setStyle(style);
      if (vi->addStroke(s) < 0) {
        delete s;
        continue;
      }
      owner[s] = (int)si;
      ++count;
    }
    if (count > 0) {
      vi->group(start, count);
      flat[si].build(shape);
    }
    added += count;
  }
  vi->findRegions();
  for (UINT i = 0; i < vi->getRegionCount(); ++i)
    assignRegion(vi->getRegion(i), owner, flat, shapes);
  return added;
}

namespace {
int fillInside(TRegion *r, const FlatShape &f, int styleId) {
  int n = 0;
  TPointD p;
  if (r->getInternalPoint(p) && f.contains(p)) {
    r->setStyle(styleId);
    ++n;
  }
  for (UINT i = 0; i < r->getSubregionCount(); ++i)
    n += fillInside(r->getSubregion(i), f, styleId);
  return n;
}
}  // namespace

int fillRegionsInside(TVectorImage *vi, const Shape &shape, int styleId) {
  FlatShape f;
  f.build(shape);
  vi->findRegions();
  int n = 0;
  for (UINT i = 0; i < vi->getRegionCount(); ++i)
    n += fillInside(vi->getRegion(i), f, styleId);
  return n;
}

void transformSubPaths(std::vector<SubPath> &paths, const Xform &x) {
  for (SubPath &sp : paths)
    for (TPointD &p : sp.pts) p = x(p);
}

namespace {

class PathParser {
  const char *s, *end;

public:
  PathParser(const std::string &d) : s(d.c_str()), end(d.c_str() + d.size()) {}
  void skipSep() {
    while (s < end && (isspace((unsigned char)*s) || *s == ',')) ++s;
  }
  bool atEnd() {
    skipSep();
    return s >= end;
  }
  bool nextIsNumber() {
    skipSep();
    return s < end && (isdigit((unsigned char)*s) || *s == '-' || *s == '+' ||
                       *s == '.');
  }
  bool number(double &v) {
    skipSep();
    if (s >= end) return false;
    char *e = 0;
    v       = strtod(s, &e);
    if (e == s) return false;
    s = e;
    return true;
  }
  bool flag(bool &f) {
    skipSep();
    if (s >= end || (*s != '0' && *s != '1')) return false;
    f = (*s == '1');
    ++s;
    return true;
  }
  char command() {
    skipSep();
    return s < end ? *s++ : 0;
  }
};

void arcToCubics(const TPointD &p0, double rx, double ry, double phiDeg,
                 bool largeArc, bool sweep, const TPointD &p1,
                 std::vector<TPointD> &pts) {
  if (rx == 0 || ry == 0 || nearlyEqual(p0, p1)) {
    pts.push_back(p0 * (2.0 / 3) + p1 * (1.0 / 3));
    pts.push_back(p0 * (1.0 / 3) + p1 * (2.0 / 3));
    pts.push_back(p1);
    return;
  }
  rx         = std::fabs(rx);
  ry         = std::fabs(ry);
  double phi = phiDeg * M_PI / 180, cp = cos(phi), sp = sin(phi);
  double dx = (p0.x - p1.x) / 2, dy = (p0.y - p1.y) / 2;
  double x1 = cp * dx + sp * dy, y1 = -sp * dx + cp * dy;
  double lambda = (x1 * x1) / (rx * rx) + (y1 * y1) / (ry * ry);
  if (lambda > 1) {
    rx *= sqrt(lambda);
    ry *= sqrt(lambda);
  }
  double num = rx * rx * ry * ry - rx * rx * y1 * y1 - ry * ry * x1 * x1;
  double den = rx * rx * y1 * y1 + ry * ry * x1 * x1;
  double co  = sqrt(std::max(0.0, num / den)) * (largeArc == sweep ? -1 : 1);
  double cxp = co * rx * y1 / ry, cyp = -co * ry * x1 / rx;
  double cx = cp * cxp - sp * cyp + (p0.x + p1.x) / 2;
  double cy = sp * cxp + cp * cyp + (p0.y + p1.y) / 2;
  auto ang  = [](double ux, double uy, double vx, double vy) {
    double a = atan2(ux * vy - uy * vx, ux * vx + uy * vy);
    return a;
  };
  double t1 = ang(1, 0, (x1 - cxp) / rx, (y1 - cyp) / ry);
  double dt = ang((x1 - cxp) / rx, (y1 - cyp) / ry, (-x1 - cxp) / rx,
                  (-y1 - cyp) / ry);
  if (!sweep && dt > 0) dt -= 2 * M_PI;
  if (sweep && dt < 0) dt += 2 * M_PI;
  int n    = (int)std::ceil(std::fabs(dt) / (M_PI / 2) - 1e-9);
  double h = dt / n, k = 4.0 / 3.0 * tan(h / 4);
  auto pt  = [&](double t, double ddx, double ddy) {
    double ex = rx * cos(t), ey = ry * sin(t);
    (void)ddx;
    (void)ddy;
    return TPointD(cp * ex - sp * ey + cx, sp * ex + cp * ey + cy);
  };
  auto der = [&](double t) {
    double ex = -rx * sin(t), ey = ry * cos(t);
    return TPointD(cp * ex - sp * ey, sp * ex + cp * ey);
  };
  for (int i = 0; i < n; ++i) {
    double a = t1 + i * h, b = a + h;
    TPointD A = pt(a, 0, 0), B = pt(b, 0, 0);
    pts.push_back(A + der(a) * k);
    pts.push_back(B - der(b) * k);
    pts.push_back(B);
  }
  pts.back() = p1;
}

}  // namespace

bool parseSvgPath(const std::string &d, std::vector<SubPath> &out,
                  std::string &err) {
  PathParser p(d);
  TPointD cur, start, lastCtrl;
  char lastCmd = 0;
  SubPath *sp  = 0;
  auto lineTo  = [&](const TPointD &q) {
    sp->pts.push_back(cur * (2.0 / 3) + q * (1.0 / 3));
    sp->pts.push_back(cur * (1.0 / 3) + q * (2.0 / 3));
    sp->pts.push_back(q);
    cur = q;
  };
  auto ensure = [&]() {
    if (!sp) {
      out.emplace_back();
      sp         = &out.back();
      sp->closed = false;
      sp->pts.push_back(cur);
      start = cur;
    }
  };
  char cmd = 0;
  while (!p.atEnd()) {
    if (!p.nextIsNumber()) {
      cmd = p.command();
    } else if (!cmd) {
      err = "path data must start with a command";
      return false;
    }
    bool rel = islower((unsigned char)cmd);
    char C   = toupper((unsigned char)cmd);
    TPointD o = rel ? cur : TPointD();
    double v[7];
    auto read = [&](int n) {
      for (int i = 0; i < n; ++i)
        if (!p.number(v[i])) {
          err = std::string("bad number after command ") + cmd;
          return false;
        }
      return true;
    };
    switch (C) {
    case 'M': {
      if (!read(2)) return false;
      cur = o + TPointD(v[0], v[1]);
      out.emplace_back();
      sp         = &out.back();
      sp->closed = false;
      sp->pts.push_back(cur);
      start = cur;
      cmd   = rel ? 'l' : 'L';  // implicit lineto for following pairs
      break;
    }
    case 'L':
      if (!read(2)) return false;
      ensure();
      lineTo(o + TPointD(v[0], v[1]));
      break;
    case 'H':
      if (!read(1)) return false;
      ensure();
      lineTo(TPointD(rel ? cur.x + v[0] : v[0], cur.y));
      break;
    case 'V':
      if (!read(1)) return false;
      ensure();
      lineTo(TPointD(cur.x, rel ? cur.y + v[0] : v[0]));
      break;
    case 'C':
      if (!read(6)) return false;
      ensure();
      sp->pts.push_back(o + TPointD(v[0], v[1]));
      lastCtrl = o + TPointD(v[2], v[3]);
      sp->pts.push_back(lastCtrl);
      cur = o + TPointD(v[4], v[5]);
      sp->pts.push_back(cur);
      break;
    case 'S': {
      if (!read(4)) return false;
      ensure();
      char lc  = toupper((unsigned char)lastCmd);
      TPointD c1 = (lc == 'C' || lc == 'S') ? cur * 2 - lastCtrl : cur;
      sp->pts.push_back(c1);
      lastCtrl = o + TPointD(v[0], v[1]);
      sp->pts.push_back(lastCtrl);
      cur = o + TPointD(v[2], v[3]);
      sp->pts.push_back(cur);
      break;
    }
    case 'Q':
    case 'T': {
      TPointD q, e;
      if (C == 'Q') {
        if (!read(4)) return false;
        q = o + TPointD(v[0], v[1]);
        e = o + TPointD(v[2], v[3]);
      } else {
        if (!read(2)) return false;
        char lc = toupper((unsigned char)lastCmd);
        q       = (lc == 'Q' || lc == 'T') ? cur * 2 - lastCtrl : cur;
        e       = o + TPointD(v[0], v[1]);
      }
      ensure();
      sp->pts.push_back(cur + (q - cur) * (2.0 / 3));
      sp->pts.push_back(e + (q - e) * (2.0 / 3));
      sp->pts.push_back(e);
      lastCtrl = q;
      cur      = e;
      break;
    }
    case 'A': {
      bool la, sw;
      if (!p.number(v[0]) || !p.number(v[1]) || !p.number(v[2]) ||
          !p.flag(la) || !p.flag(sw) || !p.number(v[3]) || !p.number(v[4])) {
        err = "bad arc parameters";
        return false;
      }
      ensure();
      TPointD e = o + TPointD(v[3], v[4]);
      arcToCubics(cur, v[0], v[1], v[2], la, sw, e, sp->pts);
      cur = e;
      break;
    }
    case 'Z':
      if (sp) {
        if (!nearlyEqual(cur, start)) lineTo(start);
        sp->closed = true;
      }
      cur = start;
      sp  = 0;
      cmd = 0;
      break;
    default:
      err = std::string("unsupported path command ") + cmd;
      return false;
    }
    lastCmd = C == 'Z' ? 0 : cmd;
    if (C == 'Z') lastCmd = 0;
  }
  // drop degenerate subpaths (a lone moveto)
  std::vector<SubPath> kept;
  for (SubPath &s : out)
    if (s.pts.size() >= 4) kept.push_back(s);
  out.swap(kept);
  return true;
}

}  // namespace ScriptShapes
