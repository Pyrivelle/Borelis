#pragma once
#include <QtCore>
namespace borelis {
enum class Kind { Ship, Plane, Helicopter, Center, Base };
struct TrackPoint {
  qint64 utcMs = 0;
  QPointF ll;
};
struct Motion {
  QPointF ll;
  double knots = 0, heading = 0;
  QString navigation, link;
  QDateTime distressUtc;
  QString emergency, risks;
};
struct Capability {
  QString resourceId, stationId, task, services;
  double iceMeters = 0, rangeKm = 0;
  int capacity = 0;
};
struct Target {
  Kind kind = Kind::Ship;
  QString id, name;
  bool managed = false;
  QString mmsi, shipClass, equipment, communications;
  int crew = 0;
  QString jurisdiction, contact, support;
  qint64 updatedMs = 0;
  Motion state;
  Capability rescue;
  QList<TrackPoint> track;
  bool distress() const { return state.distressUtc.isValid(); }
  bool resource() const { return !rescue.resourceId.isEmpty(); }
  bool fixed() const { return kind == Kind::Center || kind == Kind::Base; }
  bool aircraft() const {
    return kind == Kind::Plane || kind == Kind::Helicopter;
  }
  QString typeName() const;
  QString status() const;
};
struct Viewer {
  QString ownShip;
  QStringList roles(const Target &) const;
};
struct Dataset {
  QMap<QString, Target> objects;
  QString initialOwn;
  qint64 utcMs = 0;
};
struct RangeResult {
  QString id;
  double km;
};
class TargetManager {
public:
  void replace(Dataset d);
  const QMap<QString, Target> &all() const { return scene.objects; }
  const Target *find(QString objectOrResourceId) const;
  QList<RangeResult> nearby(const QString &origin, double km) const;
  QStringList search(QString text) const;
  const Dataset &snapshot() const { return scene; }
  quint64 revision() const { return serial; }
  void advance(qint64 milliseconds, const QSet<QString> &participants = {});
  bool setDistress(QString id, QString emergency, QString risks);
  bool setManaged(QString id, bool value);
  std::function<bool(QPointF)> onLand;

private:
  Dataset scene;
  quint64 serial = 0;
  QHash<QString, QString> byResource;
};
QString positionText(QPointF ll, int precision = 4);
QString headingText(double deg);
QString speedText(double knots);
} // namespace borelis
