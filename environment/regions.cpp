#include "regions.h"
#include "geodesy.h"

namespace borelis {
namespace {
constexpr double rad = 0.017453292519943295;
double cross(QPointF u, QPointF v) { return u.x() * v.y() - u.y() * v.x(); }
double canonical(double lon) { return std::remainder(lon, 360.); }
bool seam(QPointF a, QPointF b) {
  return (std::abs(a.x() - b.x()) < 1e-10 &&
          std::abs(std::abs(canonical(a.x())) - 180) < 1e-9) ||
         (a.y() == b.y() && std::abs(a.y()) >= 89.99999999);
}
bool isIce(Zone z) { return z == Zone::Marginal || z == Zone::Pack; }
double area(const Ring &ring) {
  if (ring.size() < 3)
    return 0;
  Ring path;
  QPointF a = ring.back();
  for (auto b : ring) {
    // The source defines straight longitude/latitude edges. Densify parallels
    // before measuring on the WGS 84 ellipsoid, including clipping parallels.
    int n = std::max(1, int(std::ceil(std::abs(a.x() - b.x()) / .1)));
    for (int i = 1; i <= n; ++i)
      path.append(a + (b - a) * (double(i) / n));
    a = b;
  }
  return polygonAreaKm2(path);
}
Ring cut(const Ring &ring, int axis, double bound, bool keepHigh) {
  Ring out;
  if (ring.isEmpty())
    return out;
  auto offset = [&](QPointF p) { return (axis ? p.y() : p.x()) - bound; };
  auto a = ring.last();
  double u = offset(a);
  for (auto b : ring) {
    double v = offset(b);
    bool inA = keepHigh ? u >= 0 : u <= 0, inB = keepHigh ? v >= 0 : v <= 0;
    if (inA != inB)
      out.append(a + (b - a) * (u / (u - v)));
    if (inB)
      out.append(b);
    a = b;
    u = v;
  }
  return out;
}
} // namespace
QString zoneName(Zone z) {
  switch (z) {
  case Zone::Land:
    return "陆地";
  case Zone::Pack:
    return "密集冰区";
  case Zone::Marginal:
    return "边缘冰区";
  default:
    return "冰区面外";
  }
}
QString concentration(Zone z) {
  if (z == Zone::Pack)
    return "80%–100%";
  if (z == Zone::Marginal)
    return "10%–80%";
  return "无分级";
}
int Regions::band(double y) {
  return std::clamp(int((y + 90) * perDegree), 0, bandCount - 1);
}
Regions::Vec Regions::unit(QPointF p) {
  double c = std::cos(p.y() * rad);
  return {c * std::cos(p.x() * rad), c * std::sin(p.x() * rad),
          std::sin(p.y() * rad)};
}
double Regions::lowerBound(Vec p, const Chord &c) {
  auto a = c.u, b = c.v;
  double x = p.x - a.x, y = p.y - a.y, z = p.z - a.z;
  double dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
  double t = std::clamp((x * dx + y * dy + z * dz) /
                            std::max(1.e-30, dx * dx + dy * dy + dz * dz),
                        0., 1.);
  x -= dx * t;
  y -= dy * t;
  z -= dz * t;
  // Lower than the minimum WGS 84 meridional radius. The straight chord
  // can deviate from the lon/lat curve by at most (|dlon|+|dlat|)^2/8.
  return 6335. * std::max(0., std::sqrt(x * x + y * y + z * z) - c.sag);
}
void Regions::add(Surface s) {
  if (s.rings.isEmpty() || s.rings.first().size() < 3)
    return;
  const int id = int(shapes.size());
  Bounds bounds{1e9, 1e9, -1e9, -1e9};
  for (const auto &ring : std::as_const(s.rings)) {
    if (ring.size() < 3)
      continue;
    auto a = ring.last();
    for (auto b : ring) {
      bounds.x1 = std::min(bounds.x1, b.x());
      bounds.x2 = std::max(bounds.x2, b.x());
      bounds.y1 = std::min(bounds.y1, b.y());
      bounds.y2 = std::max(bounds.y2, b.y());
      if (a == b)
        continue;
      bool indexDistance = isIce(s.zone) && !seam(a, b);
      auto count =
          indexDistance
              ? std::max(1, int(std::ceil((b - a).manhattanLength() / .25)))
              : 1;
      for (int j = 0; j < count; ++j) {
        auto u = a + (b - a) * (double(j) / count),
             v = a + (b - a) * (double(j + 1) / count);
        int k = int(edges.size());
        edges.push_back({u, v, id});
        for (int l = band(std::min(u.y(), v.y()));
             l <= band(std::max(u.y(), v.y())); ++l)
          bands[l].push_back(k);
        if (indexDistance) {
          double delta = (v - u).manhattanLength() * rad;
          chords.push_back({unit(u), unit(v), k, delta * delta / 8});
        }
      }
      a = b;
    }
  }
  shapes.emplace_back(std::move(s));
  boxes.push_back(bounds);
}
Hit Regions::at(QPointF ll) const {
  if (!std::isfinite(ll.x()) || !std::isfinite(ll.y()) || std::abs(ll.y()) > 90)
    return {};
  const double y = std::clamp(ll.y(), -89.999999999, 89.999999999);
  double x = canonical(ll.x());
  if (x == 180)
    x = -180;
  Hit result;
  int current = -1;
  bool inside = false, touch = false, relevant = false;
  double px = x;
  auto finish = [&] {
    if (current < 0 || (!inside && !touch))
      return;
    const auto &shape = shapes[current];
    if (result.zone == Zone::Outside || shape.zone == Zone::Pack)
      result = {shape.zone, shape.sourceId};
  };
  // Each latitude band is grouped by polygon. Even/odd parity includes
  // interior rings without ever consulting a tessellated render mesh.
  for (int k : bands[band(y)]) {
    const auto &e = edges[k];
    if (e.shape != current) {
      finish();
      current = e.shape;
      inside = touch = false;
      const auto &b = boxes[current];
      px = x;
      if (px < b.x1)
        px += 360;
      else if (px > b.x2)
        px -= 360;
      relevant = px >= b.x1 && px <= b.x2 && y >= b.y1 && y <= b.y2;
    }
    if (!relevant)
      continue;
    auto a = e.a, b = e.b;
    if (y < std::min(a.y(), b.y()) || y > std::max(a.y(), b.y()))
      continue;
    if ((a.y() > y) != (b.y() > y)) {
      double ix = a.x() + (b.x() - a.x()) * (y - a.y()) / (b.y() - a.y());
      if (px < ix)
        inside = !inside;
      if (std::abs(px - ix) < 1e-11)
        touch = true;
    } else if (a.y() == b.y() && px >= std::min(a.x(), b.x()) &&
               px <= std::max(a.x(), b.x()))
      touch = true;
  }
  finish();
  return result;
}
Environment Regions::query(QPointF p) const {
  Environment result;
  result.hit = at(p);
  if (chords.empty() || !std::isfinite(p.x()) || !std::isfinite(p.y()) ||
      std::abs(p.y()) > 90)
    return result;
  auto v = unit(p);
  struct Candidate {
    double bound;
    int index;
  };
  std::vector<Candidate> heap;
  heap.reserve(chords.size());
  bool packExists = false;
  for (auto &c : chords) {
    heap.push_back({lowerBound(v, c), c.edge});
    if (shapes[edges[c.edge].shape].zone == Zone::Pack)
      packExists = true;
  }
  auto farther = [](const Candidate &a, const Candidate &b) {
    return a.bound > b.bound;
  };
  std::make_heap(heap.begin(), heap.end(), farther);
  while (!heap.empty()) {
    auto item = heap.front();
    bool seekOuter = item.bound < result.iceEdge.km,
         seekPack = packExists && item.bound < result.packEdge.km;
    if (!seekOuter && !seekPack)
      break;
    std::pop_heap(heap.begin(), heap.end(), farther);
    heap.pop_back();
    const auto &e = edges[item.index];
    if (!seekOuter && shapes[e.shape].zone != Zone::Pack)
      continue;
    auto d = e.b - e.a, m = (e.a + e.b) / 2;
    auto n = QPointF(-d.y(), d.x()) *
             (std::min(1.e-7, d.manhattanLength() * .01) / d.manhattanLength());
    auto l = at(m + n).zone, r = at(m - n).zone;
    bool outer = seekOuter && (isIce(l) != isIce(r));
    bool pack = seekPack && ((l == Zone::Pack) != (r == Zone::Pack));
    if (!outer && !pack)
      continue;
    // Minimise ellipsoidal distance along the original, unclipped segment.
    double lo = 0, hi = 1;
    auto dist = [&](double t) { return distanceKm(p, e.a + d * t); };
    constexpr double ratio = .6180339887498949;
    double a = 1 - ratio, b = ratio, fa = dist(a), fb = dist(b);
    for (int i = 0; i < 24; ++i) {
      if (fa < fb) {
        hi = b;
        b = a;
        fb = fa;
        a = hi - (hi - lo) * ratio;
        fa = dist(a);
      } else {
        lo = a;
        a = b;
        fa = fb;
        b = lo + (hi - lo) * ratio;
        fb = dist(b);
      }
    }
    for (double t : {0., (lo + hi) * .5, 1.}) {
      auto ll = e.a + d * t;
      ll.setX(canonical(ll.x()));
      double km = distanceKm(p, ll);
      if (outer && km < result.iceEdge.km)
        result.iceEdge = {km, ll};
      if (pack && km < result.packEdge.km)
        result.packEdge = {km, ll};
    }
  }
  return result;
}
Distribution Regions::distribution(double west, double south, double east,
                                   double north) const {
  Distribution result;
  if (!(west >= -180 && west <= 180 && east >= -180 && east <= 180 &&
        south >= -90 && north <= 90 && north > south))
    return result;
  if (east < west)
    east += 360;
  QSet<int> seen;
  // Pieces smaller than a hemisphere also handle a 360 degree request.
  for (double lo = west; lo < east; lo += 90) {
    double hi = std::min(lo + 90, east);
    result.totalKm2 +=
        area({{lo, south}, {hi, south}, {hi, north}, {lo, north}});
    for (int i = 0; i < int(shapes.size()); ++i) {
      auto bounds = boxes[i];
      auto &s = shapes[i];
      if (!isIce(s.zone) || bounds.y1 >= north || bounds.y2 <= south)
        continue;
      for (int shift = -360; shift <= 720; shift += 360) {
        double l = lo - shift, h = hi - shift;
        if (bounds.x1 >= h || bounds.x2 <= l)
          continue;
        double km2 = 0;
        int sign = 1;
        for (const auto &ring : s.rings) {
          auto q =
              cut(cut(cut(cut(ring, 0, l, true), 0, h, false), 1, south, true),
                  1, north, false);
          km2 += sign * area(q);
          sign = -1;
        }
        if (km2 > 1e-8) {
          seen.insert(s.sourceId);
          (s.zone == Zone::Pack ? result.packKm2 : result.marginalKm2) += km2;
        }
      }
    }
  }
  result.parts = seen.size();
  return result;
}
void Regions::leg(QPointF a, QPointF b, double km, RouteResult &out,
                  bool withGeometry) const {
  if (km <= 1e-10)
    return;
  b.setX(a.x() + canonical(b.x() - a.x()));
  auto d = b - a;
  auto mid = (a + b) / 2;
  double ymin = std::min(a.y(), b.y()), ymax = std::max(a.y(), b.y());
  std::vector<double> cuts{0., 1.};
  for (int j = band(ymin); j <= band(ymax); ++j)
    for (int k : bands[j]) {
      auto &e = edges[k];
      if (std::max(e.a.y(), e.b.y()) < ymin ||
          std::min(e.a.y(), e.b.y()) > ymax)
        continue;
      auto s = e.b - e.a;
      auto start = e.a;
      start.rx() += 360 * std::round((mid.x() - e.a.x()) / 360);
      double den = cross(d, s);
      if (std::abs(den) < 1.e-17) {
        if (std::abs(cross(start - a, d)) < 1e-14 &&
            QPointF::dotProduct(d, d) > 0) {
          for (auto pt : {start, start + s}) {
            auto t = QPointF::dotProduct(pt - a, d) / QPointF::dotProduct(d, d);
            if (t > 0 && t < 1)
              cuts.push_back(t);
          }
        }
        continue;
      }
      auto t = cross(start - a, s) / den, u = cross(start - a, d) / den;
      if (t > 0 && t < 1 && u >= 0 && u <= 1)
        cuts.push_back(t);
    }
  std::sort(cuts.begin(), cuts.end());
  for (size_t i = 1; i < cuts.size(); ++i) {
    double low = cuts[i - 1], high = cuts[i];
    if (high - low < 1e-12)
      continue;
    auto zone = at(a + d * ((low + high) / 2)).zone;
    if (zone == Zone::Marginal)
      out.marginalKm += km * (high - low);
    if (zone == Zone::Pack)
      out.packKm += km * (high - low);
    if (withGeometry) {
      auto along = [&](double ratio) {
        auto pt = a + d * ratio;
        pt.setX(canonical(pt.x()));
        return pt;
      };
      if (out.parts.isEmpty() || out.parts.constLast().zone != zone)
        out.parts.append(RoutePart{zone, {along(low)}, 0.});
      auto &part = out.parts.last();
      part.path << along(high);
      part.km += km * (high - low);
    }
  }
  out.totalKm += km;
}
RouteResult Regions::route(const QList<QPointF> &points,
                           bool withGeometry) const {
  RouteResult out;
  for (qsizetype i = 1; i < points.size(); ++i) {
    auto a = points[i - 1], b = points[i];
    double az, km = distanceKm(a, b, &az);
    if (!std::isfinite(km))
      throw QString("航线坐标无效");
    // Intersect each short geodesic chord with all candidate source edges,
    // including thin ice bands narrower than the integration step.
    int n = std::max(1, int(std::ceil(km / 2.)));
    auto p = a;
    for (int j = 1; j <= n; ++j) {
      auto q = j == n ? b : advanceKm(a, az, km * j / n);
      leg(p, q, km / n, out, withGeometry);
      p = q;
    }
  }
  return out;
}
} // namespace borelis
