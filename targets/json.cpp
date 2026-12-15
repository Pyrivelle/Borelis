#include "json.h"
namespace borelis {
namespace {
using Object = QJsonObject;
QString iso(qint64 ms) {
  return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC)
      .toString(Qt::ISODateWithMs);
}
void check(bool ok, QString error) {
  if (!ok)
    throw error;
}
void keys(const Object &o, QString allowed) {
  auto list = allowed.split(' ');
  for (auto k : o.keys())
    check(list.contains(k), "未知字段 " + k);
}
QString text(const Object &o, QString k, bool optional = false) {
  if (optional && !o.contains(k))
    return {};
  auto v = o.value(k);
  auto s = v.toString().trimmed();
  check(v.isString() && (optional || !s.isEmpty()) && s.size() <= 1024,
        k + " 应为有效文本");
  return s;
}
double number(const Object &o, QString k, double low, double high) {
  auto v = o.value(k);
  auto n = v.toDouble();
  check(v.isDouble() && std::isfinite(n) && n >= low && n <= high,
        k + " 缺少数值或超出范围");
  return n;
}
int count(const Object &o, QString k) {
  auto n = number(o, k, 0, 1000000);
  check(n == std::floor(n), k + " 应为整数");
  return int(n);
}
QString identifier(const Object &o, QString key = "id") {
  auto v = text(o, key).toUpper();
  static const QRegularExpression pattern("^[A-Z0-9][A-Z0-9_.-]{0,63}$");
  check(pattern.match(v).hasMatch(), key + " 无效 " + v);
  return v;
}
qint64 timestamp(const Object &o, QString key = "utc") {
  QString s = text(o, key);
  static const QRegularExpression form(
      R"(^[0-9]{4}-[0-9]{2}-[0-9]{2}T[0-9]{2}:[0-9]{2}:[0-9]{2}(\.[0-9]{1,3})?Z$)");
  auto dt = QDateTime::fromString(s, Qt::ISODateWithMs);
  check(dt.isValid() && form.match(s).hasMatch() && dt.toMSecsSinceEpoch() > 0,
        key + " 请用 UTC 时间，如 2026-12-14T00:10:00Z");
  return dt.toMSecsSinceEpoch();
}
const QMap<QString, Kind> types{{"ship", Kind::Ship},
                                {"plane", Kind::Plane},
                                {"helicopter", Kind::Helicopter},
                                {"base", Kind::Base},
                                {"center", Kind::Center}};
Object encode(const Target &t) {
  auto &s = t.state;
  Object o{{"id", t.id},
           {"type", types.key(t.kind)},
           {"name", t.name},
           {"lon", s.ll.x()},
           {"lat", s.ll.y()}};
  if (t.fixed()) {
    o["region"] = t.jurisdiction;
    o["contact"] = t.contact;
    o["support"] = t.support;
    return o;
  }
  o["speedKn"] = s.knots;
  o["headingDeg"] = s.heading;
  if (t.kind == Kind::Ship) {
    o["mmsi"] = t.mmsi;
    o["shipClass"] = t.shipClass;
    o["crew"] = t.crew;
    o["equipment"] = t.equipment;
    o["communications"] = t.communications;
    o["managed"] = t.managed;
    o["navigation"] = s.navigation;
    o["link"] = s.link;
    if (t.distress())
      o["distress"] =
          Object{{"utc", s.distressUtc.toUTC().toString(Qt::ISODateWithMs)},
                 {"emergency", s.emergency},
                 {"risks", s.risks}};
  }
  if (t.resource()) {
    auto &c = t.rescue;
    Object r{{"id", c.resourceId},   {"stationId", c.stationId},
             {"task", c.task},       {"services", c.services},
             {"rangeKm", c.rangeKm}, {"capacity", c.capacity}};
    if (!t.aircraft())
      r["iceMeters"] = c.iceMeters;
    o["rescue"] = r;
  }
  return o;
}
Object merge(const Object &old, const Object &patch) {
  Object result = old;
  for (auto key : patch.keys()) {
    auto value = patch[key];
    if (value.isNull() && old.contains(key) &&
        (key == "rescue" || key == "distress"))
      result.remove(key);
    else if (value.isObject() && old[key].isObject()) {
      Object sub = old[key].toObject();
      auto edit = value.toObject();
      for (auto k : edit.keys())
        sub.insert(k, edit[k]);
      result[key] = sub;
    } else
      result[key] = value;
  }
  return result;
}
Target decode(const Object &o, qint64 utc) {
  Target t;
  auto &s = t.state;
  t.id = identifier(o);
  t.updatedMs = utc;
  auto type = text(o, "type");
  check(types.contains(type), "类型无效 " + type);
  t.kind = types.value(type);
  t.name = text(o, "name");
  s.ll = {number(o, "lon", -180, 180), number(o, "lat", -90, 90)};
  QString common = "id type name lon lat";
  if (t.fixed()) {
    keys(o, common + " region contact support");
    t.jurisdiction = text(o, "region", true);
    t.contact = text(o, "contact", true);
    t.support = text(o, "support", true);
    return t;
  }
  common += " speedKn headingDeg rescue";
  s.knots = number(o, "speedKn", 0, 2000);
  s.heading = number(o, "headingDeg", 0, 360);
  check(s.heading < 360, "headingDeg 应小于 360");
  if (!t.aircraft()) {
    common += " mmsi shipClass managed navigation link equipment "
              "communications crew distress";
    t.mmsi = text(o, "mmsi");
    check(QRegularExpression("^[0-9]{9}$").match(t.mmsi).hasMatch(),
          "MMSI 应为九位数字文本");
    t.shipClass = text(o, "shipClass");
    t.crew = count(o, "crew");
    t.equipment = text(o, "equipment", true);
    t.communications = text(o, "communications", true);
    check(!o.contains("managed") || o["managed"].isBool(),
          "managed 应为布尔值");
    t.managed = o["managed"].toBool();
    s.navigation = text(o, "navigation");
    s.link = text(o, "link");
    if (o.contains("distress") && !o["distress"].isNull()) {
      auto event = o["distress"].toObject();
      keys(event, "utc emergency risks");
      s.distressUtc =
          QDateTime::fromMSecsSinceEpoch(timestamp(event), QTimeZone::UTC);
      s.emergency = text(event, "emergency");
      s.risks = text(event, "risks", true);
    }
  }
  keys(o, common);
  if (t.aircraft() || (o.contains("rescue") && !o["rescue"].isNull())) {
    auto r = o["rescue"].toObject();
    auto &c = t.rescue;
    keys(r, QString("id stationId task services rangeKm capacity") +
                (t.aircraft() ? "" : " iceMeters"));
    c.resourceId = identifier(r);
    c.stationId = identifier(r, "stationId");
    c.task = text(r, "task");
    c.services = text(r, "services");
    c.rangeKm = number(r, "rangeKm", 0, 1000000);
    c.capacity = count(r, "capacity");
    if (t.aircraft())
      check(c.resourceId == t.id, "航空器 ID 应与资源 ID 一致");
    else
      c.iceMeters = number(r, "iceMeters", 0, 100);
  }
  return t;
}
} // namespace
QByteArray readPacket(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly) || file.size() > 33554432)
    throw "无法读取 JSON 或超过 32 MiB " + path;
  return file.readAll();
}
Packet decodePacket(const QByteArray &bytes, const Dataset &current) {
  check(bytes.size() <= 33554432, "JSON 超过 32 MiB");
  QJsonParseError error;
  auto doc = QJsonDocument::fromJson(bytes, &error);
  check(doc.isObject(), QString("JSON 结构错误（字节 %1）%2")
                            .arg(error.offset)
                            .arg(error.errorString()));
  auto o = doc.object();
  keys(o, "version mode utc ownShipId targets");
  check(o["version"].toDouble() == 1, "只支持 version 1");
  auto mode = text(o, "mode");
  check(mode == "snapshot" || mode == "patch", "mode 应为 snapshot 或 patch");
  Packet packet;
  packet.snapshot = mode == "snapshot";
  auto &d = packet.data;
  if (!packet.snapshot)
    d = current;
  auto stamp = timestamp(o);
  d.utcMs = std::max(d.utcMs, stamp);
  if (o.contains("ownShipId")) {
    check(packet.snapshot, "仅快照可以指定默认本船");
    if (!o["ownShipId"].isNull())
      d.initialOwn = identifier(o, "ownShipId");
  }
  auto list = o["targets"].toArray();
  check(!list.isEmpty() && list.size() <= 100000,
        "targets 需要非空数组，最多 100000 项");
  QSet<QString> ids;
  for (qsizetype i = 0; i < list.size(); ++i) {
    auto row = list.at(i).toObject();
    try {
      auto id = identifier(row);
      check(!ids.contains(id), "重复 ID " + id);
      ids.insert(id);
      auto it = d.objects.constFind(id);
      bool existing = it != d.objects.cend();
      qint64 reported = stamp;
      if (row.contains("updatedUtc")) {
        check(packet.snapshot, "patch 使用包级 utc");
        reported = timestamp(row, "updatedUtc");
        row.remove("updatedUtc");
        check(reported <= stamp, "updatedUtc 晚于快照时间");
      }
      check(row.contains("lon") == row.contains("lat"), "经纬度应同时更新");
      auto t = decode(existing ? merge(encode(*it), row) : row, reported);
      if (existing) {
        check(t.kind == it->kind, "不能更改已有目标类型");
        check(stamp >= it->updatedMs, "收到过期更新 " + id);
        if (stamp == it->updatedMs) {
          check(encode(*it) == encode(t), "同一时间的数据冲突 " + id);
          continue;
        }
        t.track = it->track;
        static const QSet<QString> motionFields{
            "id",         "lon",        "lat",  "speedKn",
            "headingDeg", "navigation", "link", "distress"};
        auto fields = row.keys();
        if (!t.fixed() &&
            std::all_of(fields.cbegin(), fields.cend(),
                        [](const auto &k) { return motionFields.contains(k); }))
          packet.stateOnly.insert(id);
      }
      if (!t.fixed() && (!existing || row.contains("lon"))) {
        t.track.append({reported, t.state.ll});
        if (t.track.size() > 2881)
          t.track.removeFirst();
      }
      d.objects.insert(id, std::move(t));
      packet.changed.append(id);
    } catch (const QString &e) {
      throw QString("targets[%1] %2  %3").arg(i).arg(row["id"].toString(), e);
    }
  }
  QSet<QString> mmsis, resources;
  for (const auto &t : std::as_const(d.objects)) {
    if (t.kind == Kind::Ship) {
      check(!mmsis.contains(t.mmsi), "MMSI 重复 " + t.mmsi);
      mmsis.insert(t.mmsi);
    }
    if (!t.resource())
      continue;
    auto &c = t.rescue;
    check(!resources.contains(c.resourceId) &&
              (t.aircraft() || !d.objects.contains(c.resourceId)),
          "资源 ID 冲突 " + c.resourceId);
    resources.insert(c.resourceId);
    auto st = d.objects.constFind(c.stationId);
    check(st != d.objects.cend() && st->fixed(),
          t.id + " 引用无效站点 " + c.stationId);
  }
  check(d.initialOwn.isEmpty() ||
            (d.objects.contains(d.initialOwn) &&
             d.objects.value(d.initialOwn).kind == Kind::Ship),
        "默认本船不存在");
  return packet;
}
QByteArray encodeSnapshot(const Dataset &d) {
  QJsonArray targets;
  for (auto &t : d.objects) {
    auto row = encode(t);
    if (t.updatedMs > 0 && t.updatedMs != d.utcMs)
      row["updatedUtc"] = iso(t.updatedMs);
    targets.append(row);
  }
  Object o{{"version", 1},
           {"mode", "snapshot"},
           {"utc", iso(d.utcMs)},
           {"targets", targets}};
  if (!d.initialOwn.isEmpty())
    o["ownShipId"] = d.initialOwn;
  return QJsonDocument(o).toJson();
}
} // namespace borelis
