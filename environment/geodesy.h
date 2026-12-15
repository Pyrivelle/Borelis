#pragma once
#include <QtCore>
namespace borelis {
// All coordinates are (longitude, latitude), WGS 84.
double distanceKm(QPointF a, QPointF b, double *azimuth = nullptr);
QPointF advanceKm(QPointF ll, double initialAzimuth, double km,
                  double *finalAzimuth = nullptr);
double normalizedHeading(double deg);
double polygonAreaKm2(const QList<QPointF> &ring);
QList<QPointF> interpolateArc(QPointF a, QPointF b, double maxStepKm = 15);
} // namespace borelis
