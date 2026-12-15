#include "geodesy.h"
#include <geodesic.h>
namespace borelis {
namespace {
const geod_geodesic &earth() {
  static const auto g = []() {
    geod_geodesic result;
    geod_init(&result, 6378137, 1 / 298.257223563);
    return result;
  }();
  return g;
}
} // namespace
double normalizedHeading(double x) {
  return std::fmod(std::fmod(x, 360.) + 360., 360.);
}
double distanceKm(QPointF a, QPointF b, double *azimuth) {
  double meters;
  geod_inverse(&earth(), a.y(), a.x(), b.y(), b.x(), &meters, azimuth, nullptr);
  if (azimuth)
    *azimuth = normalizedHeading(*azimuth);
  return meters / 1000.;
}
QPointF advanceKm(QPointF p, double az, double km, double *end) {
  QPointF q;
  geod_direct(&earth(), p.y(), p.x(), az, km * 1000, &q.ry(), &q.rx(), end);
  if (end)
    *end = normalizedHeading(*end);
  return q;
}
double polygonAreaKm2(const QList<QPointF> &ring) {
  geod_polygon p;
  geod_polygon_init(&p, 0);
  for (auto q : ring)
    geod_polygon_addpoint(&earth(), &p, q.y(), q.x());
  double area = 0;
  geod_polygon_compute(&earth(), &p, 0, 1, &area, nullptr);
  return std::abs(area) * 1e-6;
}
QList<QPointF> interpolateArc(QPointF a, QPointF b, double maxStepKm) {
  double az, km = distanceKm(a, b, &az);
  int n = std::max(1, int(std::ceil(km / std::max(.1, maxStepKm))));
  QList<QPointF> points{a};
  for (int i = 1; i < n; ++i)
    points.append(advanceKm(a, az, km * i / n));
  points.append(b);
  return points;
}
} // namespace borelis
