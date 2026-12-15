#include "model.h"
#include "geodesy.h"
namespace borelis {
QString Target::typeName() const {
  switch (kind) {
  case Kind::Ship:
    return shipClass;
  case Kind::Plane:
    return "固定翼飞机";
  case Kind::Helicopter:
    return "直升机";
  case Kind::Center:
    return "搜救中心";
  case Kind::Base:
    return "救援基地";
  }
  return {};
}
QString Target::status() const {
  if (distress())
    return "遇险 · " + state.emergency;
  if (fixed())
    return "固定站点";
  if (aircraft())
    return rescue.task;
  return state.navigation;
}
QStringList Viewer::roles(const Target &t) const {
  QStringList out;
  if (!ownShip.isEmpty() && t.id == ownShip)
    out << "本船";
  if (t.managed)
    out << "受管理";
  if (t.resource())
    out << "救援力量";
  if (t.distress())
    out << "遇险";
  if (out.isEmpty())
    out << (t.kind == Kind::Ship ? "AIS 船舶" : t.typeName());
  return out;
}
void TargetManager::replace(Dataset d) {
  QHash<QString, QString> aliases;
  for (const auto &t : std::as_const(d.objects)) {
    if (t.resource()) {
      auto id = t.rescue.resourceId;
      if (aliases.contains(id) || (d.objects.contains(id) && t.id != id))
        throw QString("资源 ID 冲突 ") + id;
      aliases.insert(id, t.id);
    }
  }
  scene = std::move(d);
  byResource = std::move(aliases);
  ++serial;
}
const Target *TargetManager::find(QString id) const {
  id = id.trimmed().toUpper();
  auto it = scene.objects.constFind(byResource.value(id, id));
  return it == scene.objects.cend() ? nullptr : &it.value();
}
QList<RangeResult> TargetManager::nearby(const QString &id,
                                         double radius) const {
  QList<RangeResult> out;
  auto origin = find(id);
  if (!origin)
    return out;
  for (auto &t : scene.objects)
    if (t.resource() && t.id != origin->id) {
      auto km = distanceKm(origin->state.ll, t.state.ll);
      if (km <= radius)
        out.append({t.id, km});
    }
  std::sort(out.begin(), out.end(), [](auto &a, auto &b) {
    return a.km == b.km ? a.id < b.id : a.km < b.km;
  });
  return out;
}
QStringList TargetManager::search(QString query) const {
  query = query.trimmed();
  QStringList ids;
  for (auto &t : scene.objects) {
    QString haystack = t.id + " " + t.name + " " + t.mmsi + " " +
                       t.rescue.resourceId + " " + t.typeName() + " " +
                       t.status();
    if (query.isEmpty() || haystack.contains(query, Qt::CaseInsensitive))
      ids << t.id;
  }
  return ids;
}
void TargetManager::advance(qint64 milliseconds,
                            const QSet<QString> &participants) {
  if (milliseconds > 0)
    ++serial;
  // No more than 30 simulated seconds per step.
  while (milliseconds > 0) {
    qint64 delta = std::min<qint64>(milliseconds, 30000);
    scene.utcMs += delta;
    milliseconds -= delta;
    for (auto &t : scene.objects) {
      auto &s = t.state;
      if (t.fixed() || s.knots <= 0 ||
          (!participants.isEmpty() && !participants.contains(t.id)))
        continue;
      t.updatedMs = scene.utcMs;
      double bearing;
      auto next = advanceKm(s.ll, s.heading, s.knots * 1.852 * delta / 3600000.,
                            &bearing);
      if (onLand && t.kind == Kind::Ship && onLand(next)) {
        s.knots = 0;
        s.navigation = "模拟停航（陆地）";
      } else {
        s.ll = next;
        s.heading = bearing;
      }
      if (t.track.isEmpty() ||
          scene.utcMs - t.track.constLast().utcMs >= 30000 || !s.knots) {
        t.track.append({scene.utcMs, s.ll});
        if (t.track.size() > 2881)
          t.track.removeFirst();
      }
    }
  }
}
bool TargetManager::setDistress(QString id, QString emergency, QString risks) {
  auto t = scene.objects.find(id);
  if (t == scene.objects.end() || t->kind != Kind::Ship)
    return false;
  t->updatedMs = scene.utcMs;
  t->state.emergency = emergency.trimmed();
  t->state.risks = t->state.emergency.isEmpty() ? QString() : risks.trimmed();
  t->state.distressUtc =
      t->state.emergency.isEmpty()
          ? QDateTime()
          : QDateTime::fromMSecsSinceEpoch(scene.utcMs, QTimeZone::UTC);
  ++serial;
  return true;
}
bool TargetManager::setManaged(QString id, bool value) {
  auto t = scene.objects.find(id);
  if (t == scene.objects.end() || t->kind != Kind::Ship)
    return false;
  t->updatedMs = scene.utcMs;
  t->managed = value;
  ++serial;
  return true;
}
QString positionText(QPointF p, int precision) {
  return QString("%1°%2  %3°%4")
      .arg(std::abs(p.x()), 0, 'f', precision)
      .arg(p.x() < 0 ? "W" : "E")
      .arg(std::abs(p.y()), 0, 'f', precision)
      .arg(p.y() < 0 ? "S" : "N");
}
QString headingText(double deg) {
  return QString("%1°").arg(qRound(normalizedHeading(deg)) % 360, 3, 10,
                            QChar('0'));
}
QString speedText(double speed) {
  return QString::number(speed, 'f', 1) + " kn";
}
} // namespace borelis
