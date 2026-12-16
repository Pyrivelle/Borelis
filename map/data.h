#pragma once
#include "regions.h"
#include <QtCore>
#include <array>
#include <memory>
#include <ogr_spatialref.h>
#include <vector>

constexpr double rim = 60, meridian = 0;
// The normal lens reaches 60 N. The largest rectangular focus view needs
// almost 2.8 times this radius at its corners. Include a latitude margin.
constexpr double polarSouth = 10;
constexpr double polarRotation = 165; // EPSG:3413's -45 to 120 E at 6 o'clock
using Transform =
    std::unique_ptr<OGRCoordinateTransformation,
                    decltype(&OCTDestroyCoordinateTransformation)>;
Transform conversion(OGRSpatialReference from, OGRSpatialReference to);
struct Projection {
  Transform forward, reverse;
  double radius, coverage;
  Projection();
  QPointF polar(QPointF p) const;
  QPointF geographic(QPointF p) const;
};
// Projection coordinates are Y-up, Qt coordinates Y-down. The frame is in
// logical pixels and belongs to the viewport, never to the moving camera.
struct Camera {
  QPointF center;
  double zoom = 1;
  double rotation = 0; // clockwise degrees from the initial polar chart
  static constexpr double maxZoom = 512.;
  static QRectF defaultFrame(QSize size, QPointF half) {
    double s =
        .46 * std::min(size.width() / half.x(), size.height() / half.y());
    auto mid = QPointF(size.width() * .5, size.height() * .5);
    return {mid - half * s, mid + half * s};
  }
  double scale(const QRectF &frame, QPointF half) const {
    return .5 * zoom *
           std::min(frame.width() / half.x(), frame.height() / half.y());
  }
  double scale(QSize size, QPointF half) const {
    return scale(defaultFrame(size, half), half);
  }
  QPointF basis() const {
    auto a = qDegreesToRadians(rotation);
    return {std::cos(a), std::sin(a)};
  }
  // R(theta) * flipY is its own inverse.
  QPointF transform(QPointF d) const {
    auto t = basis();
    return {d.x() * t.x() + d.y() * t.y(), d.x() * t.y() - d.y() * t.x()};
  }
  QPointF screen(QPointF p, const QRectF &frame, QPointF half) const {
    return frame.center() + transform(p - center) * scale(frame, half);
  }
  QPointF map(QPointF p, const QRectF &frame, QPointF half) const {
    return center + transform(p - frame.center()) / scale(frame, half);
  }
  QPointF screen(QPointF p, QSize size, QPointF half) const {
    return screen(p, defaultFrame(size, half), half);
  }
  QPointF map(QPointF p, QSize size, QPointF half) const {
    return map(p, defaultFrame(size, half), half);
  }
  static double turnDelta(QPointF from, QPointF to) {
    return qRadiansToDegrees(std::atan2(from.x() * to.y() - from.y() * to.x(),
                                        QPointF::dotProduct(from, to)));
  }
  void rotate(double degrees) {
    rotation = std::fmod(rotation + degrees, 360.);
    if (rotation < 0)
      rotation += 360.;
  }
  void limit(QPointF h, bool world) {
    // Reserve the half-extent of the visible footprint at either boundary.
    h *= 1. - 1. / zoom;
    if (world) {
      rotation = 0;
      center = {std::clamp(center.x(), -h.x(), h.x()),
                std::clamp(center.y(), -h.y(), h.y())};
    } else if (auto l = std::hypot(center.x(), center.y()); l > h.x())
      center *= h.x() / l;
  }
  void magnify(double factor, QPointF anchor, QPointF h, bool world) {
    double was = zoom;
    zoom = std::clamp(zoom * factor, 1., maxZoom);
    center = anchor + (center - anchor) * (was / zoom);
    limit(h, world);
  }
};
using Point = std::array<double, 2>;
struct Mesh {
  std::vector<Point> points;
  std::vector<unsigned> indices;
  void line(Point a, Point b) {
    points.push_back(a);
    points.push_back(b);
  }
};
enum Layer {
  Sea,
  Marginal,
  Pack,
  Land,
  Grid,
  Coast,
  Frame,
  MarginalEdge,
  PackEdge,
  GridMedium,
  GridFine,
  Count
};
using Chart = std::array<Mesh, Count>;
struct Atlas {
  Chart views[2];
  QDate iceDate;
  std::shared_ptr<const borelis::Regions> regions;
  QString sha256;
  int marginalCount = 0, packCount = 0;
  QString path, info, error, warning;
  int repaired = 0, empty = 0, skipped = 0;
};
using MapData = std::shared_ptr<const Atlas>;
MapData loadMap(QString path, QString crs = {});
MapData readIce(const QString &archive);
QDate iceProductDate(QString stem);
void geometryTests();
