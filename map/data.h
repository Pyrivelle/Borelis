#pragma once
#include "regions.h"
#include <QtCore>
#include <array>
#include <memory>
#include <ogr_spatialref.h>
#include <vector>

constexpr double rim = 60, meridian = 0;
using Transform =
    std::unique_ptr<OGRCoordinateTransformation,
                    decltype(&OCTDestroyCoordinateTransformation)>;
Transform conversion(OGRSpatialReference from, OGRSpatialReference to);
struct Projection {
  Transform forward, reverse;
  double radius;
  Projection();
  QPointF polar(QPointF p) const;
  QPointF geographic(QPointF p) const;
};
struct Camera {
  QPointF center;
  double zoom = 1;
  double scale(QSize size, QPointF half) const {
    return .46 * zoom *
           std::min(size.width() / half.x(), size.height() / half.y());
  }
  QPointF screen(QPointF p, QSize s, QPointF half) const {
    auto d = (p - center) * scale(s, half);
    return QPointF(s.width() / 2., s.height() / 2.) + QPointF(d.x(), -d.y());
  }
  QPointF map(QPointF p, QSize s, QPointF half) const {
    return center + QPointF(p.x() - s.width() / 2., s.height() / 2. - p.y()) /
                        scale(s, half);
  }
  void limit(QPointF h, bool world) {
    if (world)
      center = {std::clamp(center.x(), -h.x(), h.x()),
                std::clamp(center.y(), -h.y(), h.y())};
    else if (auto l = std::hypot(center.x(), center.y()); l > h.x())
      center *= h.x() / l;
  }
  void magnify(double factor, QPointF anchor, QPointF h, bool world) {
    double was = zoom;
    zoom = std::clamp(zoom * factor, 1., 512.);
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
enum Layer { Sea, Marginal, Pack, Land, Grid, Coast, Frame, Count };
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
