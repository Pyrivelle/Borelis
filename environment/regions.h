#pragma once
#include <QtCore>
#include <array>
#include <vector>
namespace borelis {
enum class Zone { Outside, Marginal, Pack, Land };
QString zoneName(Zone);
QString concentration(Zone);
using Ring = QList<QPointF>;
struct Surface {
  Zone zone;
  int sourceId;
  QList<Ring> rings; // Unclipped WGS 84 exterior followed by holes.
};
struct Hit {
  Zone zone = Zone::Outside;
  int sourceId = -1;
};
struct Nearest {
  double km = std::numeric_limits<double>::infinity();
  QPointF ll;
  bool valid() const { return std::isfinite(km); }
};
struct Environment {
  Hit hit;
  Nearest iceEdge, packEdge;
};
struct Distribution {
  double totalKm2 = 0, marginalKm2 = 0, packKm2 = 0;
  int parts = 0;
};
struct RoutePart {
  Zone zone;
  Ring path;
  double km = 0;
};
struct RouteResult {
  double totalKm = 0, marginalKm = 0, packKm = 0;
  QList<RoutePart> parts;
  bool crossesIce() const { return marginalKm + packKm > 1.e-8; }
};
class Regions {
public:
  // Construct in one worker, publish read-only. WGS 84 positions, degrees.
  void add(Surface surface);
  Hit at(QPointF ll) const;
  Environment query(QPointF ll) const;
  // Geographic box. West > east means it straddles the date line.
  Distribution distribution(double west, double south, double east,
                            double north) const;
  RouteResult route(const QList<QPointF> &waypoints,
                    bool withGeometry = false) const;
  const std::vector<Surface> &originals() const { return shapes; }

private:
  struct Edge {
    QPointF a, b;
    int shape;
  };
  struct Vec {
    double x, y, z;
  };
  struct Chord {
    Vec u, v;
    int edge;
    double sag;
  };
  struct Bounds {
    double x1, y1, x2, y2;
  };
  std::vector<Surface> shapes;
  std::vector<Bounds> boxes;
  std::vector<Edge> edges;
  std::vector<Chord> chords;
  static constexpr int perDegree = 10;
  static constexpr int bandCount = 180 * perDegree;
  std::array<std::vector<int>, bandCount> bands;
  static int band(double lat);
  static Vec unit(QPointF p);
  static double lowerBound(Vec p, const Chord &c);
  void leg(QPointF p, QPointF q, double km, RouteResult &,
           bool withGeometry) const;
};
} // namespace borelis
