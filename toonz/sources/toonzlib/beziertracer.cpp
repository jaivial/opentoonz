#include "beziertracer.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>

namespace BezierTracer {

using ScriptShapes::SubPath;

namespace {

typedef std::vector<unsigned char> Mask;

//------------------------------------------------------------------
// masks

Mask figureMask(const std::vector<double> &lum, int W, int H, double bg) {
  Mask visited(W * H, 0);
  std::deque<int> q;
  auto push = [&](int x, int y) {
    int i = y * W + x;
    if (!visited[i] && lum[i] >= bg) {
      visited[i] = 1;
      q.push_back(i);
    }
  };
  for (int x = 0; x < W; ++x) push(x, 0), push(x, H - 1);
  for (int y = 0; y < H; ++y) push(0, y), push(W - 1, y);
  while (!q.empty()) {
    int i = q.front();
    q.pop_front();
    int x = i % W, y = i / W;
    if (x > 0) push(x - 1, y);
    if (x < W - 1) push(x + 1, y);
    if (y > 0) push(x, y - 1);
    if (y < H - 1) push(x, y + 1);
  }
  Mask fig(W * H);
  for (int i = 0; i < W * H; ++i) fig[i] = !visited[i];
  return fig;
}

//! removes 4-connected components of value 'v' smaller than minArea
//! (components touching the border are kept when v == 0: they are outside)
void removeSmall(Mask &m, int W, int H, unsigned char v, int minArea) {
  std::vector<int> label(W * H, -1);
  std::vector<int> comp;
  for (int s = 0; s < W * H; ++s) {
    if (m[s] != v || label[s] >= 0) continue;
    comp.clear();
    bool border = false;
    label[s]    = s;
    comp.push_back(s);
    for (size_t k = 0; k < comp.size(); ++k) {
      int i = comp[k], x = i % W, y = i / W;
      if (x == 0 || y == 0 || x == W - 1 || y == H - 1) border = true;
      int nb[4] = {x > 0 ? i - 1 : -1, x < W - 1 ? i + 1 : -1,
                   y > 0 ? i - W : -1, y < H - 1 ? i + W : -1};
      for (int j : nb)
        if (j >= 0 && m[j] == v && label[j] < 0) {
          label[j] = s;
          comp.push_back(j);
        }
    }
    if ((int)comp.size() < minArea && !(v == 0 && border))
      for (int i : comp) m[i] = 1 - v;
  }
}

//------------------------------------------------------------------
// 1D k-means on a 256 bins histogram; returns centers light -> dark

std::vector<double> kmeans1d(const std::vector<double> &hist, int k) {
  double total = 0;
  for (double h : hist) total += h;
  std::vector<double> c(k);
  // quantile initialisation
  double acc = 0;
  int qi     = 0;
  for (int v = 0; v < 256 && qi < k; ++v) {
    acc += hist[v];
    while (qi < k && acc >= total * (qi + 0.5) / k) c[qi++] = v;
  }
  for (; qi < k; ++qi) c[qi] = 255;
  for (int it = 0; it < 100; ++it) {
    std::vector<double> sum(k, 0), cnt(k, 0);
    for (int v = 0; v < 256; ++v) {
      if (hist[v] == 0) continue;
      int best = 0;
      for (int j = 1; j < k; ++j)
        if (std::fabs(v - c[j]) < std::fabs(v - c[best])) best = j;
      sum[best] += v * hist[v];
      cnt[best] += hist[v];
    }
    bool changed = false;
    for (int j = 0; j < k; ++j)
      if (cnt[j] > 0) {
        double nc = sum[j] / cnt[j];
        if (std::fabs(nc - c[j]) > 1e-3) changed = true;
        c[j] = nc;
      }
    if (!changed) break;
  }
  std::sort(c.begin(), c.end(), std::greater<double>());
  return c;
}

//------------------------------------------------------------------
// crack-grid contour tracing: closed loops of pixel-corner vertices,
// figure on the right (outer loops clockwise on screen, holes ccw)

const int DX[4] = {1, 0, -1, 0}, DY[4] = {0, 1, 0, -1};

void traceLoops(const Mask &m, int W, int H,
                std::vector<std::vector<TPointD>> &loops) {
  int VW = W + 1, NV = (W + 1) * (H + 1);
  std::vector<int8_t> outA(NV, -1), outB(NV, -1);
  std::vector<uint8_t> usedA(NV, 0), usedB(NV, 0);
  auto at = [&](int x, int y) {
    return x >= 0 && y >= 0 && x < W && y < H && m[y * W + x];
  };
  auto add = [&](int x, int y, int dir) {
    int v = y * VW + x;
    if (outA[v] < 0)
      outA[v] = dir;
    else
      outB[v] = dir;
  };
  for (int y = 0; y < H; ++y)
    for (int x = 0; x < W; ++x) {
      if (!m[y * W + x]) continue;
      if (!at(x, y - 1)) add(x, y, 0);
      if (!at(x + 1, y)) add(x + 1, y, 1);
      if (!at(x, y + 1)) add(x + 1, y + 1, 2);
      if (!at(x - 1, y)) add(x, y + 1, 3);
    }
  for (int s = 0; s < NV; ++s) {
    // start on regular vertices only (every loop has some)
    if (outB[s] >= 0) continue;
    while (outA[s] >= 0 && !usedA[s]) {
      std::vector<TPointD> loop;
      int v   = s;
      int din = -1;
      for (;;) {
        if (v == s && !loop.empty()) break;
        int dir = -1;
        bool a  = outA[v] >= 0 && !usedA[v];
        bool b  = outB[v] >= 0 && !usedB[v];
        bool saddle = outB[v] >= 0;
        if (a && b) {
          // saddle: turn right (keeps diagonal figure pixels apart)
          int want = din < 0 ? outA[v] : (din + 1) % 4;
          if (outA[v] == want)
            dir = outA[v], usedA[v] = 1;
          else
            dir = outB[v], usedB[v] = 1;
        } else if (a)
          dir = outA[v], usedA[v] = 1;
        else if (b)
          dir = outB[v], usedB[v] = 1;
        else
          break;
        TPointD pt(v % VW, v / VW);
        if (saddle && din >= 0) {
          // the two loops through a saddle vertex would touch: pull this one
          // towards its own figure pixel so that strokes never touch
          pt += TPointD(DX[dir] - DX[din], DY[dir] - DY[din]) * 0.25;
        }
        loop.push_back(pt);
        v   = (v % VW + DX[dir]) + (v / VW + DY[dir]) * VW;
        din = dir;
      }
      if (loop.size() >= 4) loops.push_back(loop);
    }
  }
}

//------------------------------------------------------------------
// Schneider's cubic fitting (Graphics Gems, "An Algorithm for
// Automatically Fitting Digitized Curves")

inline TPointD unit(const TPointD &p) {
  double n = std::sqrt(p.x * p.x + p.y * p.y);
  return n > 1e-12 ? p * (1.0 / n) : TPointD(1, 0);
}
inline double dot(const TPointD &a, const TPointD &b) {
  return a.x * b.x + a.y * b.y;
}

TPointD bez(const TPointD *b, double t) {
  double u = 1 - t;
  return b[0] * (u * u * u) + b[1] * (3 * u * u * t) + b[2] * (3 * u * t * t) +
         b[3] * (t * t * t);
}

class Fitter {
  const std::vector<TPointD> &d;
  double errSq;
  std::vector<TPointD> &out;

public:
  int curves = 0;
  Fitter(const std::vector<TPointD> &pts, double err, std::vector<TPointD> &o)
      : d(pts), errSq(err * err), out(o) {}

  void emit(const TPointD *b) {
    out.push_back(b[1]);
    out.push_back(b[2]);
    out.push_back(b[3]);
    ++curves;
  }

  void generate(int first, int last, const std::vector<double> &u,
                const TPointD &t1, const TPointD &t2, TPointD *b) {
    int n       = last - first + 1;
    double C[2][2] = {{0, 0}, {0, 0}}, X[2] = {0, 0};
    const TPointD &p0 = d[first], &p3 = d[last];
    for (int i = 0; i < n; ++i) {
      double t = u[i], s = 1 - t;
      double b0 = s * s * s, b1 = 3 * t * s * s, b2 = 3 * t * t * s,
             b3 = t * t * t;
      TPointD a1 = t1 * b1, a2 = t2 * b2;
      C[0][0] += dot(a1, a1);
      C[0][1] += dot(a1, a2);
      C[1][1] += dot(a2, a2);
      TPointD tmp = d[first + i] - (p0 * (b0 + b1) + p3 * (b2 + b3));
      X[0] += dot(a1, tmp);
      X[1] += dot(a2, tmp);
    }
    C[1][0]      = C[0][1];
    double det   = C[0][0] * C[1][1] - C[1][0] * C[0][1];
    double alpha1 = 0, alpha2 = 0;
    if (std::fabs(det) > 1e-12) {
      alpha1 = (X[0] * C[1][1] - X[1] * C[0][1]) / det;
      alpha2 = (C[0][0] * X[1] - C[1][0] * X[0]) / det;
    }
    double seg = std::sqrt(norm2(p3 - p0));
    double eps = 1e-6 * seg;
    if (alpha1 < eps || alpha2 < eps || alpha1 > seg || alpha2 > seg)
      alpha1 = alpha2 = seg / 3;
    b[0] = p0;
    b[1] = p0 + t1 * alpha1;
    b[2] = p3 + t2 * alpha2;
    b[3] = p3;
  }

  double maxError(int first, int last, const TPointD *b,
                  const std::vector<double> &u, int &split) {
    double m = 0;
    split    = (first + last) / 2;
    for (int i = first + 1; i < last; ++i) {
      double e = norm2(bez(b, u[i - first]) - d[i]);
      if (e >= m) m = e, split = i;
    }
    return m;
  }

  void reparam(int first, int last, std::vector<double> &u, const TPointD *b) {
    TPointD q1[3] = {(b[1] - b[0]) * 3, (b[2] - b[1]) * 3, (b[3] - b[2]) * 3};
    TPointD q2[2] = {(q1[1] - q1[0]) * 2, (q1[2] - q1[1]) * 2};
    for (int i = first; i <= last; ++i) {
      double t = u[i - first], s = 1 - t;
      TPointD q  = bez(b, t);
      TPointD d1 = q1[0] * (s * s) + q1[1] * (2 * s * t) + q1[2] * (t * t);
      TPointD d2 = q2[0] * s + q2[1] * t;
      TPointD diff = q - d[i];
      double num = dot(diff, d1), den = dot(d1, d1) + dot(diff, d2);
      if (std::fabs(den) > 1e-12) u[i - first] = std::min(1.0, std::max(0.0, t - num / den));
    }
  }

  void fit(int first, int last, TPointD t1, TPointD t2, int depth = 0) {
    int n = last - first + 1;
    TPointD b[4];
    if (n == 2 || depth > 40) {
      double dist = std::sqrt(norm2(d[last] - d[first])) / 3;
      b[0] = d[first], b[1] = d[first] + t1 * dist, b[2] = d[last] + t2 * dist,
      b[3] = d[last];
      emit(b);
      return;
    }
    std::vector<double> u(n, 0);
    for (int i = 1; i < n; ++i)
      u[i] = u[i - 1] + std::sqrt(norm2(d[first + i] - d[first + i - 1]));
    for (int i = 1; i < n; ++i) u[i] /= u[n - 1] > 0 ? u[n - 1] : 1;
    generate(first, last, u, t1, t2, b);
    int split;
    double err = maxError(first, last, b, u, split);
    if (err < errSq) {
      emit(b);
      return;
    }
    if (err < errSq * 16) {
      for (int it = 0; it < 6; ++it) {
        reparam(first, last, u, b);
        generate(first, last, u, t1, t2, b);
        err = maxError(first, last, b, u, split);
        if (err < errSq) {
          emit(b);
          return;
        }
      }
    }
    if (split <= first) split = first + 1;
    if (split >= last) split = last - 1;
    TPointD tc = unit(d[split - 1] - d[split + 1]);
    fit(first, split, t1, tc, depth + 1);
    fit(split, last, tc * -1, t2, depth + 1);
  }
};

//------------------------------------------------------------------

std::vector<TPointD> smoothOpen(const std::vector<TPointD> &p, double sigma) {
  int n = (int)p.size();
  if (sigma <= 0 || n < 3) return p;
  int r = (int)std::ceil(2.5 * sigma);
  std::vector<double> w(r + 1);
  for (int i = 0; i <= r; ++i) w[i] = std::exp(-0.5 * i * i / (sigma * sigma));
  std::vector<TPointD> s(p);
  for (int i = 1; i < n - 1; ++i) {
    // shrink the window near the (fixed) ends so corners stay sharp
    int rr = std::min(r, std::min(i, n - 1 - i));
    TPointD acc;
    double ws = 0;
    for (int k = -rr; k <= rr; ++k) {
      acc += p[i + k] * w[std::abs(k)];
      ws += w[std::abs(k)];
    }
    s[i] = acc * (1.0 / ws);
  }
  return s;
}

std::vector<TPointD> smoothClosed(const std::vector<TPointD> &p,
                                  double sigma) {
  int n = (int)p.size();
  if (sigma <= 0) return p;
  int r = std::min((int)std::ceil(2.5 * sigma), (n - 1) / 2);
  std::vector<double> w(r + 1);
  for (int i = 0; i <= r; ++i) w[i] = std::exp(-0.5 * i * i / (sigma * sigma));
  std::vector<TPointD> s(n);
  for (int i = 0; i < n; ++i) {
    TPointD acc;
    double ws = 0;
    for (int k = -r; k <= r; ++k) {
      acc += p[((i + k) % n + n) % n] * w[std::abs(k)];
      ws += w[std::abs(k)];
    }
    s[i] = acc * (1.0 / ws);
  }
  return s;
}

//! corner detection on the raw crack polygon, gaussian smoothing of the
//! pieces between corners (removes the pixel staircase), cubic fitting.
SubPath fitLoop(const std::vector<TPointD> &P, const Params &prm,
                int &curveCount) {
  int N = (int)P.size();
  int w = std::max(1, std::min(prm.cornerWindow, N / 4));
  std::vector<double> ang(N);
  for (int i = 0; i < N; ++i) {
    TPointD a = P[i] - P[(i - w + N) % N], b = P[(i + w) % N] - P[i];
    double c = dot(unit(a), unit(b));
    ang[i]   = std::acos(std::max(-1.0, std::min(1.0, c))) * 180 / M_PI;
  }
  std::vector<int> corners;
  for (int i = 0; i < N; ++i) {
    if (ang[i] < prm.cornerAngle) continue;
    bool isMax = true;
    for (int k = -w; k <= w && isMax; ++k) {
      if (!k) continue;
      int j = (i + k + N) % N;
      if (ang[j] > ang[i] || (ang[j] == ang[i] && k < 0)) isMax = false;
    }
    if (isMax) corners.push_back(i);
  }

  SubPath sp;
  sp.closed = true;
  std::vector<TPointD> out;
  if (corners.empty()) {
    std::vector<TPointD> s = smoothClosed(P, prm.smoothness);
    s.push_back(s[0]);
    out.push_back(s[0]);
    TPointD t = unit(s[1] - s[N - 1]);
    Fitter f(s, prm.tolerance, out);
    f.fit(0, N, t, t * -1);
    curveCount += f.curves;
  } else {
    int nc = (int)corners.size();
    out.push_back(P[corners[0]]);
    for (int c = 0; c < nc; ++c) {
      int a = corners[c], b = corners[(c + 1) % nc];
      int len = (b - a + N) % N;
      if (len == 0) len = N;
      std::vector<TPointD> seg(len + 1);
      for (int i = 0; i <= len; ++i) seg[i] = P[(a + i) % N];
      seg     = smoothOpen(seg, prm.smoothness);
      int m   = std::min(3, len);
      TPointD t1 = unit(seg[m] - seg[0]), t2 = unit(seg[len - m] - seg[len]);
      Fitter f(seg, prm.tolerance, out);
      f.fit(0, len, t1, t2);
      curveCount += f.curves;
    }
  }
  sp.pts.swap(out);
  return sp;
}

}  // namespace

void trace(const std::vector<TPixel32> &rgba, int W, int H, const Params &p,
           Result &res) {
  res.width  = W;
  res.height = H;
  res.levels.clear();
  int n = W * H;
  std::vector<double> lum(n);
  std::vector<TPixelD> col(n);
  for (int i = 0; i < n; ++i) {
    // premultiplied pixels composited on white
    const TPixel32 &c = rgba[i];
    double r = c.r + (255 - c.m), g = c.g + (255 - c.m), b = c.b + (255 - c.m);
    col[i]   = TPixelD(r, g, b, 255);
    lum[i]   = 0.299 * r + 0.587 * g + 0.114 * b;
  }
  Mask fig = p.useBackground ? figureMask(lum, W, H, p.background)
                             : Mask(n, 1);
  if (p.turdsize > 0) {
    removeSmall(fig, W, H, 1, p.turdsize);
    removeSmall(fig, W, H, 0, p.turdsize);
  }

  // tone classes
  std::vector<double> centers;
  std::vector<int> label(n, -1);
  if (!p.thresholds.empty()) {
    std::vector<double> th(p.thresholds);
    std::sort(th.begin(), th.end(), std::greater<double>());
    for (int i = 0; i < n; ++i)
      if (fig[i]) {
        int l = 0;
        while (l < (int)th.size() && lum[i] < th[l]) ++l;
        label[i] = l;
      }
    centers.assign(th.size() + 1, 0);
  } else {
    std::vector<double> hist(256, 0);
    for (int i = 0; i < n; ++i)
      if (fig[i]) hist[std::max(0, std::min(255, (int)std::lround(lum[i])))]++;
    centers = kmeans1d(hist, std::max(1, p.k));
    for (int i = 0; i < n; ++i)
      if (fig[i]) {
        int best = 0;
        for (int j = 1; j < (int)centers.size(); ++j)
          if (std::fabs(lum[i] - centers[j]) < std::fabs(lum[i] - centers[best]))
            best = j;
        label[i] = best;
      }
  }
  int k = (int)centers.size();
  res.levels.resize(k);
  std::vector<double> sr(k, 0), sg(k, 0), sb(k, 0), sl(k, 0);
  std::vector<int> cnt(k, 0);
  for (int i = 0; i < n; ++i)
    if (label[i] >= 0) {
      int l = label[i];
      sr[l] += col[i].r, sg[l] += col[i].g, sb[l] += col[i].b, sl[l] += lum[i];
      cnt[l]++;
    }
  for (int l = 0; l < k; ++l) {
    Level &lv     = res.levels[l];
    lv.pixelCount = cnt[l];
    double c      = std::max(1, cnt[l]);
    lv.lum        = cnt[l] ? sl[l] / c : centers[l];
    lv.color = cnt[l] ? TPixel32((int)std::lround(sr[l] / c),
                                 (int)std::lround(sg[l] / c),
                                 (int)std::lround(sb[l] / c))
                      : TPixel32((int)lv.lum, (int)lv.lum, (int)lv.lum);
  }

  // stacked masks: layer l covers every pixel at least as dark as l
  for (int l = 0; l < k; ++l) {
    Mask m(n, 0);
    int on = 0;
    for (int i = 0; i < n; ++i)
      if (l == 0 ? fig[i] : label[i] >= l) m[i] = 1, ++on;
    if (!on) continue;
    if (p.turdsize > 0 && l > 0) {
      removeSmall(m, W, H, 1, p.turdsize);
      removeSmall(m, W, H, 0, p.turdsize);
    }
    std::vector<std::vector<TPointD>> loops;
    traceLoops(m, W, H, loops);
    for (const auto &loop : loops) {
      SubPath sp = fitLoop(loop, p, res.levels[l].curveCount);
      if (sp.pts.size() >= 4) res.levels[l].paths.push_back(sp);
    }
  }
}

}  // namespace BezierTracer
