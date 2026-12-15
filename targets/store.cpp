#include "store.h"
#include "json.h"
namespace borelis {
QString Store::defaultPath() {
  return QStandardPaths::writableLocation(
             QStandardPaths::AppLocalDataLocation) +
         "/situation.sqlite";
}
Store::Store(const QString &path) {
  if (!QDir().mkpath(QFileInfo(path).absolutePath()))
    throw QString("无法创建数据库目录 ") + path;
  db = QSqlDatabase::addDatabase("QSQLITE", QUuid::createUuid().toString());
  db.setDatabaseName(path);
  try {
    if (!db.open())
      throw "SQLite 打开失败 " + db.lastError().text();
    run("PRAGMA busy_timeout=5000");
    auto version = run("PRAGMA user_version");
    version.next();
    int v = version.value(0).toInt();
    version.finish();
    if (v > 1)
      throw QString("数据库版本较新，请升级程序");
    QFile sql(":/schema.sql");
    if (!sql.open(QIODevice::ReadOnly))
      throw QString("找不到内置表结构");
    for (auto command : QString::fromUtf8(sql.readAll()).split(';')) {
      if (!command.trimmed().isEmpty())
        run(command);
    }
    auto existing = run("SELECT utc_ms FROM Simulation WHERE singleton=1");
    bool empty = !existing.next();
    existing.finish();
    if (empty)
      replace(decodePacket(readPacket(":/targets.json")).data, false);
  } catch (...) {
    close();
    throw;
  }
}
Store::~Store() { close(); }
void Store::close() {
  auto name = db.connectionName();
  db.close();
  db = QSqlDatabase();
  QSqlDatabase::removeDatabase(name);
}
QSqlQuery Store::run(QString sql, QVariantList args) const {
  QSqlQuery q(db);
  if (!q.prepare(sql))
    throw "SQLite " + q.lastError().text();
  for (auto &v : args)
    q.addBindValue(v);
  if (!q.exec())
    throw "SQLite " + q.lastError().text();
  return q;
}
void Store::transaction(std::function<void()> fn) {
  if (!db.transaction())
    throw db.lastError().text();
  try {
    fn();
    if (!db.commit())
      throw db.lastError().text();
  } catch (...) {
    db.rollback();
    throw;
  }
}
void Store::replace(const Dataset &data, bool backup) {
  if (data.objects.isEmpty())
    throw QString("目标集为空");
  if (backup) {
    auto path =
        db.databaseName() + "." +
        QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz") +
        ".bak";
    run("VACUUM INTO ?", {path});
    lastBackup = path;
  }
  transaction([&] {
    for (const auto *table :
         {"TrackPoint", "UpdateClock", "RescueCapability", "RescueResource",
          "RescueStation", "VesselState", "Vessel"})
      run(QString("DELETE FROM ") + table);
    insertProfiles(data);
    persist(data, Write::Full);
  });
}
void Store::commit(const Packet &packet) {
  if (packet.snapshot) {
    replace(packet.data);
    return;
  }
  if (packet.changed.isEmpty())
    return;
  Dataset delta, profiles;
  delta.utcMs = packet.data.utcMs;
  delta.initialOwn = packet.data.initialOwn;
  profiles.initialOwn = delta.initialOwn;
  for (auto id : packet.changed) {
    auto t = packet.data.objects.value(id);
    delta.objects.insert(id, t);
    if (!packet.stateOnly.contains(id))
      profiles.objects.insert(id, t);
  }
  transaction([&] {
    // Release unique MMSIs and resource aliases before reassigning them.
    // Movement reports never delete the vessel or the existing trail.
    for (auto &t : profiles.objects) {
      if (t.fixed())
        continue;
      run("DELETE FROM RescueResource WHERE vessel_id=? OR (vessel_id IS NULL "
          "AND id=?)",
          {t.id, t.id});
      run("DELETE FROM Vessel WHERE id=?", {t.id});
    }
    insertProfiles(profiles);
    persist(delta, Write::Patch);
  });
}
void Store::insertProfiles(const Dataset &data) {
  for (auto &t : data.objects) {
    if (t.fixed())
      run("INSERT INTO RescueStation VALUES(?,?,?,?,?,?,?,?) ON CONFLICT(id) "
          "DO UPDATE SET "
          "name=excluded.name,type=excluded.type,lon=excluded.lon,lat=excluded."
          "lat,region=excluded.region,contact=excluded.contact,support="
          "excluded.support",
          {t.id, t.name, t.kind == Kind::Center ? "center" : "base",
           t.state.ll.x(), t.state.ll.y(), t.jurisdiction, t.contact,
           t.support});
    else if (t.kind == Kind::Ship)
      run("INSERT INTO Vessel VALUES(?,?,?,?,?,?,?,?,?)",
          {t.id, t.name, t.mmsi, t.shipClass, t.crew, t.equipment,
           t.communications, int(t.managed), int(t.id == data.initialOwn)});
  }
  for (auto &t : data.objects)
    if (t.resource()) {
      auto &c = t.rescue;
      bool air = t.aircraft();
      auto value = [air](QVariant v) { return air ? v : QVariant(); };
      run("INSERT INTO RescueResource VALUES(?,?,?,?,?,?,?,?,?,?)",
          {c.resourceId,
           air ? (t.kind == Kind::Plane ? "plane" : "helicopter") : "ship",
           air ? QVariant() : QVariant(t.id), c.stationId, value(t.name),
           value(t.state.ll.x()), value(t.state.ll.y()), value(t.state.knots),
           value(t.state.heading), c.task});
      run("INSERT INTO RescueCapability VALUES(?,?,?,?,?)",
          {c.resourceId, air ? QVariant() : QVariant(c.iceMeters), c.rangeKm,
           c.capacity, c.services});
    }
}
void Store::checkpoint(const Dataset &d) {
  transaction([&] { persist(d, Write::Checkpoint); });
}
void Store::persist(const Dataset &d, Write mode) {
  qint64 last = -1;
  if (mode == Write::Checkpoint) {
    auto q = run("SELECT utc_ms FROM Simulation WHERE singleton=1");
    if (q.next())
      last = q.value(0).toLongLong();
  }
  run("INSERT OR REPLACE INTO Simulation VALUES(1,?)", {d.utcMs});
  for (auto &t : d.objects) {
    run("INSERT OR REPLACE INTO UpdateClock VALUES(?,?)", {t.id, t.updatedMs});
    if (t.fixed())
      continue;
    const auto &s = t.state;
    if (t.kind == Kind::Ship) {
      if (mode == Write::Checkpoint)
        run("UPDATE Vessel SET managed=? WHERE id=?", {int(t.managed), t.id});
      run("INSERT OR REPLACE INTO VesselState VALUES(?,?,?,?,?,?,?,?,?,?)",
          {t.id, s.ll.x(), s.ll.y(), s.knots, s.heading, s.navigation, s.link,
           s.distressUtc.toUTC().toString(Qt::ISODateWithMs), s.emergency,
           s.risks});
    } else
      run("UPDATE RescueResource SET lon=?,lat=?,speed_kn=?,heading_deg=? "
          "WHERE id=?",
          {s.ll.x(), s.ll.y(), s.knots, s.heading, t.id});
    // A patch may arrive after another object's newer report. It contributes
    // at most one position per updated object, on that object's own clock.
    auto since = mode == Write::Patch ? t.updatedMs - 1 : last;
    for (auto it = t.track.crbegin();
         it != t.track.crend() && it->utcMs > since; ++it)
      run("INSERT OR REPLACE INTO TrackPoint VALUES(?,?,?,?)",
          {t.id, it->utcMs, it->ll.x(), it->ll.y()});
    if (!t.track.isEmpty() && t.track.size() >= 2881)
      run("DELETE FROM TrackPoint WHERE object_id=? AND utc_ms<?",
          {t.id, t.track.front().utcMs});
  }
}
Dataset Store::load() const {
  Dataset d;
  auto q = run("SELECT utc_ms FROM Simulation WHERE singleton=1");
  if (!q.next())
    throw QString("未找到模拟时钟");
  d.utcMs = q.value(0).toLongLong();
  auto text = [&](int i) { return q.value(i).toString(); };
  auto point = [&](int i) {
    return QPointF(q.value(i).toDouble(), q.value(i + 1).toDouble());
  };
  q = run("SELECT "
          "v.id,v.name,v.mmsi,v.class,v.crew,v.equipment,v.comms,v.managed,v."
          "initial_own,s.lon,s.lat,s.speed_kn,s.heading_deg,s.navigation,s."
          "link,s.distress_utc,s.emergency,s.risks FROM Vessel v JOIN "
          "VesselState s ON v.id=s.vessel_id");
  while (q.next()) {
    auto &t = d.objects[text(0)];
    t.id = text(0);
    t.name = text(1);
    t.mmsi = text(2);
    t.shipClass = text(3);
    t.crew = q.value(4).toInt();
    t.equipment = text(5);
    t.communications = text(6);
    t.managed = q.value(7).toBool();
    if (q.value(8).toBool())
      d.initialOwn = t.id;
    t.state = {point(9),
               q.value(11).toDouble(),
               q.value(12).toDouble(),
               text(13),
               text(14),
               QDateTime::fromString(text(15), Qt::ISODateWithMs),
               text(16),
               text(17)};
  }
  q = run(
      "SELECT id,name,type,lon,lat,region,contact,support FROM RescueStation");
  while (q.next()) {
    auto &t = d.objects[text(0)];
    t.id = text(0);
    t.name = text(1);
    t.kind = text(2) == "center" ? Kind::Center : Kind::Base;
    t.state.ll = point(3);
    t.jurisdiction = text(5);
    t.contact = text(6);
    t.support = text(7);
  }
  q = run(
      "SELECT "
      "r.id,r.type,r.vessel_id,r.station_id,r.aircraft_name,r.lon,r.lat,r."
      "speed_kn,r.heading_deg,r.task,c.services,c.ice_m,c.range_km,c.capacity "
      "FROM RescueResource r JOIN RescueCapability c ON r.id=c.resource_id");
  while (q.next()) {
    bool air = text(1) != "ship";
    auto id = air ? text(0) : text(2);
    if (!air && !d.objects.contains(id))
      throw "未找到关联船舶 " + id;
    auto &t = d.objects[id];
    if (air) {
      t.id = id;
      t.name = text(4);
      t.kind = text(1) == "plane" ? Kind::Plane : Kind::Helicopter;
      t.state.ll = point(5);
      t.state.knots = q.value(7).toDouble();
      t.state.heading = q.value(8).toDouble();
    }
    t.rescue = {text(0),
                text(3),
                text(9),
                text(10),
                q.value(11).toDouble(),
                q.value(12).toDouble(),
                q.value(13).toInt()};
  }
  q = run("SELECT object_id,updated_ms FROM UpdateClock");
  while (q.next())
    if (d.objects.contains(text(0)))
      d.objects[text(0)].updatedMs = q.value(1).toLongLong();
  q = run("SELECT object_id,utc_ms,lon,lat FROM TrackPoint ORDER BY "
          "object_id,utc_ms");
  while (q.next())
    if (d.objects.contains(text(0)))
      d.objects[text(0)].track.append({q.value(1).toLongLong(), point(2)});
  return d;
}
void Store::recordIce(const IceVersion &v) {
  if (!v.date.isValid() || v.sha256.isEmpty())
    return;
  run("INSERT OR IGNORE INTO IceDataset VALUES(?,?,?,?,?,?,?)",
      {v.date.toString(Qt::ISODate), v.source, v.path, v.sha256, v.marginal,
       v.pack, QDateTime::currentDateTimeUtc().toString(Qt::ISODate)});
}
QList<IceVersion> Store::iceVersions() const {
  QList<IceVersion> out;
  auto q =
      run("SELECT product_date,source,path,sha256,marginal_count,pack_count "
          "FROM IceDataset ORDER BY product_date DESC,indexed_utc DESC");
  while (q.next())
    out.append({QDate::fromString(q.value(0).toString(), Qt::ISODate),
                q.value(1).toString(), q.value(2).toString(),
                q.value(3).toString(), q.value(4).toInt(), q.value(5).toInt()});
  return out;
}
} // namespace borelis
