#include "geodesy.h"
#include "json.h"
#include "model.h"
#include "store.h"
#include "xlsx.h"
#include <gdal_priv.h>
#include <iostream>
using namespace borelis;
void ensure(bool ok, QString why) {
  if (!ok)
    throw why;
}
template <class F> void rejects(F fn, QString why) {
  try {
    fn();
  } catch (const QString &) {
    return;
  }
  throw "unexpected success " + why;
}
void workbookTests(QString root) {
  auto workbook = root + "/examples/Borelis-Targets.xlsx";
  auto s = readWorkbook(workbook);
  auto x = validateWorkbook(s);
  ensure(x.objects.size() == 17 && x.initialOwn == "V001" &&
             x.objects["V002"].state.distressUtc ==
                 QDateTime::fromString("2026-12-13T07:25:00Z", Qt::ISODate),
         "Excel");
  auto invalid = s;
  invalid["Vessel"][7][2] = invalid["Vessel"][6][2];
  rejects([&] { validateWorkbook(invalid); }, "duplicate MMSI");
  invalid = s;
  invalid["RescueResource"][6][3] = "UNKNOWN";
  rejects([&] { validateWorkbook(invalid); }, "invalid station");
  invalid = s;
  invalid["VesselState"][6][2] = "95";
  rejects([&] { validateWorkbook(invalid); }, "latitude");
  invalid = s;
  invalid["VesselState"][6][3] = "";
  rejects([&] { validateWorkbook(invalid); }, "blank must not become zero");
  auto a = decodePacket(readPacket(root + "/examples/targets.json"));
  auto same = x;
  same.utcMs = a.data.utcMs;
  for (auto &t : same.objects)
    t.updatedMs = same.utcMs;
  ensure(encodeSnapshot(same) == encodeSnapshot(a.data),
         "workbook and JSON parity");
  std::cout << "Optional workbook validation and JSON parity OK" << std::endl;
}
void dataTests(QString root) {
  QTemporaryDir temp;
  ensure(temp.isValid(), "temporary directory");
  auto database = temp.filePath("数据 02.sqlite");
  auto a = decodePacket(readPacket(root + "/examples/targets.json"));
  ensure(a.snapshot && a.data.objects.size() == 17, "snapshot");
  auto copy = decodePacket(encodeSnapshot(a.data));
  ensure(encodeSnapshot(copy.data) == encodeSnapshot(a.data), "JSON roundtrip");
  auto x = a.data;
  {
    Store db(database);
    auto d = db.load();
    ensure(encodeSnapshot(d) == encodeSnapshot(a.data), "seed read");
    db.recordIce({QDate(2026, 12, 13), "USNIC", "test", "abc", 37, 81});
    auto patch = readPacket(root + "/examples/update.json");
    auto packet = decodePacket(patch, d);
    ensure(!packet.snapshot && packet.changed.size() == 2 &&
               packet.stateOnly == QSet<QString>{"V001"},
           "patch");
    db.commit(packet);
    auto updated = db.load();
    ensure(encodeSnapshot(updated) == encodeSnapshot(packet.data) &&
               updated.objects["V001"].track.size() == 2,
           "persist patch");
    ensure(decodePacket(patch, updated).changed.isEmpty(), "retry");
    auto old = patch;
    old.replace("00:10:00", "00:09:59");
    rejects([&] { decodePacket(old, updated); }, "stale state");
    auto bad = patch;
    bad.replace("00:10:00", "00:12:00");
    bad.replace("V009", "V001");
    rejects([&] { decodePacket(bad, updated); }, "duplicate id");
    auto broken = x;
    broken.objects["V002"].mmsi = broken.objects["V001"].mmsi;
    rejects([&] { db.replace(broken); }, "DB unique");
    ensure(encodeSnapshot(db.load()) == encodeSnapshot(updated) &&
               QFile::exists(db.lastBackup),
           "rollback");
    auto next = decodePacket(
        R"({"version":1,"mode":"patch","utc":"2026-12-14T00:15:00Z","targets":[{"id":"V002","distress":null},{"id":"V009","rescue":null}]})",
        updated);
    db.commit(next);
    auto clean = db.load();
    ensure(!clean.objects["V002"].distress() &&
               !clean.objects["V009"].resource() && clean.objects.size() == 17,
           "clear roles");
    db.replace(x);
    ensure(db.iceVersions().size() == 1, "preserve ice catalog");
    TargetManager m;
    m.replace(db.load());
    ensure(m.find("R001") == m.find("V003") && m.find("V009")->managed,
           "alias");
    auto ll = m.find("V001")->state.ll;
    auto base = m.find("S001")->state.ll;
    auto distress = m.find("V002")->state.ll;
    m.advance(3600000);
    ensure(m.find("V002")->state.ll == distress &&
               m.find("S001")->state.ll == base,
           "stationary");
    ensure(std::abs(distanceKm(ll, m.find("V001")->state.ll) - 12.5 * 1.852) <
               1e-6,
           "motion");
    ensure(m.find("V009")->state.ll.x() < 0, "date line");
    ensure(m.find("V001")->track.size() == 121, "samples");
    m.setDistress("V009", "机械故障", "低温");
    ensure(Viewer{"V009"}.roles(*m.find("V009")).size() == 4 &&
               Viewer{"V001"}.roles(*m.find("R006")).size() == 3,
           "role overlay");
    auto nearby = m.nearby("V002", 3000);
    ensure(!nearby.isEmpty() &&
               std::is_sorted(nearby.begin(), nearby.end(),
                              [](auto &a, auto &b) { return a.km < b.km; }),
           "nearby");
    db.checkpoint(m.snapshot());
  }
  Store reopened(database);
  auto d = reopened.load();
  ensure(d.objects["V009"].distress() && d.objects["V001"].track.size() == 121,
         "persistence");
  std::cout << "JSON, SQLite, identities, simulation and tracks OK"
            << std::endl;
}
void feedTests() {
  QTemporaryDir temp;
  ensure(temp.isValid(), "feed directory");
  Store db(temp.filePath("feed.sqlite"));
  auto d = db.load();
  auto stamp = d.utcMs;
  auto receive = [&](QByteArray bytes) {
    auto packet = decodePacket(bytes, d);
    db.commit(packet);
    d = std::move(packet.data);
  };
  auto invalid = [&](QByteArray targets) {
    auto before = encodeSnapshot(d);
    rejects(
        [&] {
          receive(
              R"({"version":1,"mode":"patch","utc":"2026-12-14T00:01:00Z","targets":)" +
              targets + '}');
        },
        "invalid feed");
    ensure(before == encodeSnapshot(db.load()) && before == encodeSnapshot(d),
           "atomic rejection");
  };
  invalid(R"([{"id":"V001","lon":14}])");
  invalid(R"([{"id":"V001","speedKn":7.2},{"id":"V002","headingDeg":360}])");
  invalid(R"([{"id":"V003","rescue":{"id":"S001"}}])");
  invalid(R"([{"id":"V003","rescue":{"stationId":"V005"}}])");
  invalid(R"([{"id":"V002","mmsi":"990020001"}])");
  invalid(R"([{"id":"V003","speed":7.2}])");
  invalid(R"([{"id":"V009","managed":1}])");
  invalid(
      R"([{"id":"V001","distress":{"utc":"2026-12-14T00:00:00","emergency":"Test"}}])");
  auto t = d.objects.value("V003");
  for (int i = 1; i <= 2881; ++i)
    t.track.append({stamp + i * 1000, t.state.ll});
  t.track.removeFirst();
  t.updatedMs = d.utcMs = stamp + 2881000;
  d.objects["V003"] = t;
  db.replace(d, false);
  QElapsedTimer timer;
  timer.start();
  for (int i = 1; i <= 100; i++) {
    auto utc = QDateTime::fromMSecsSinceEpoch(stamp + (2881 + i) * 1000,
                                              QTimeZone::UTC)
                   .toString(Qt::ISODate);
    auto bytes =
        QString(
            R"({"version":1,"mode":"patch","utc":"%1","targets":[{"id":"V003","lon":-164.5,"lat":%2,"headingDeg":%3}]})")
            .arg(utc)
            .arg(70.3 + i * .001, 0, 'f', 4)
            .arg(i)
            .toUtf8();
    receive(bytes);
    receive(bytes);
  }
  auto ms = timer.elapsed();
  // Arrival order is per target. An older observation of another vessel is
  // valid.
  receive(
      R"({"version":1,"mode":"patch","utc":"2026-12-14T00:03:00Z","targets":[{"id":"V001","lon":30,"lat":74},{"id":"R003","headingDeg":100}]})");
  receive(
      R"({"version":1,"mode":"patch","utc":"2026-12-14T00:55:00Z","targets":[{"id":"V003","rescue":{"task":"转移人员"}},{"id":"V001","managed":false}]})");
  auto reloaded = db.load();
  ensure(encodeSnapshot(reloaded) == encodeSnapshot(d), "reloaded stream");
  const auto &track = reloaded.objects["V003"].track;
  ensure(track.size() == 2881 && track.front().utcMs == stamp + 101000 &&
             track.last().utcMs == stamp + 2981000,
         "bounded trail after incremental writes");
  ensure(reloaded.objects["V001"].track.size() == 2 &&
             reloaded.objects["V003"].resource(),
         "per-object clocks and resource retention");
  std::cout << "100 JSON position changes + 100 retransmits on a full trail: "
            << ms << " ms; validation, rollback and per-object clocks OK"
            << std::endl;
}
#include "data.h"
void spatialTests() {
  Regions zone;
  zone.add({Zone::Marginal,
            1,
            {{{0, 58}, {4, 58}, {4, 64}, {0, 64}},
             {{1, 59}, {3, 59}, {3, 62}, {1, 62}}}});
  zone.add({Zone::Pack, 2, {{{4, 58}, {9, 58}, {9, 64}, {4, 64}}}});
  ensure(zone.at({2, 61}).zone == Zone::Outside &&
             zone.at({.5, 59}).zone == Zone::Marginal,
         "hole and southern data");
  auto near = zone.query({4.001, 60});
  ensure(near.hit.zone == Zone::Pack && near.packEdge.km < .06 &&
             near.iceEdge.km > 50,
         "class boundary and true ice edge");
  auto r = zone.route({{-1, 60}, {10, 60}}, true);
  ensure(r.parts.size() == 6 && r.parts[1].zone == Zone::Marginal &&
             r.parts[4].zone == Zone::Pack,
         "classified geometry with hole");
  double trace = 0;
  for (const auto &part : r.parts) {
    ensure(part.path.size() >= 2, "route segment endpoints");
    trace += part.km;
  }
  ensure(std::abs(trace - r.totalKm) < .000001, "classified geometry length");
  ensure(r.crossesIce() && r.marginalKm > 109 && r.marginalKm < 115 &&
             r.packKm > 274 && r.packKm < 282,
         "route class integration");
  auto area = zone.distribution(0, 58, 9, 64);
  ensure(area.parts == 2 && area.marginalKm2 > 0, "region");
  Regions seam;
  seam.add({Zone::Pack, 3, {{{177, 57}, {180, 57}, {180, 66}, {177, 66}}}});
  seam.add({Zone::Pack, 4, {{{-180, 57}, {-177, 57}, {-177, 66}, {-180, 66}}}});
  auto e = seam.query({179.99, 60});
  ensure(e.iceEdge.km > 150 && e.iceEdge.km < 175 && e.packEdge.km > 150,
         "no seam or 60N clipping");
  auto c = seam.route({{179, 60}, {-179, 60}});
  ensure(std::abs(c.packKm - c.totalKm) < 1.e-6 && c.totalKm < 115,
         "seam route");
  auto a = seam.distribution(179, 58, -179, 62);
  ensure(std::abs(a.packKm2 / a.totalKm2 - 1) < 1e-5, "seam area");
  Regions thin;
  thin.add(
      {Zone::Marginal, 5, {{{.1, 61}, {.10001, 61}, {.10001, 62}, {.1, 62}}}});
  auto crossing = thin.route({{0, 61.5}, {.2, 61.5}});
  ensure(crossing.marginalKm > .0004 && crossing.marginalKm < .0006,
         "thin slice");
  std::cout << "Geometry queries, clipping, route and area OK" << std::endl;
}
void liveData(QString root, QString zip) {
  auto data = decodePacket(readPacket(root + "/examples/targets.json")).data;
  auto land = loadMap(root + "/10m_physical");
  ensure(land->error.isEmpty() && land->regions, land->error);
  QElapsedTimer timer;
  timer.start();
  auto ice = readIce(zip);
  ensure(ice->error.isEmpty() && ice->regions, ice->error);
  std::cout << "ice load " << timer.elapsed() << " ms, "
            << ice->info.toStdString() << std::endl;
  for (auto &t : data.objects) {
    timer.restart();
    auto p = t.state.ll;
    auto r = ice->regions->query(p);
    std::cout << t.id.toStdString()
              << " land=" << (land->regions->at(p).zone == Zone::Land)
              << " zone=" << int(r.hit.zone) << " outer=" << r.iceEdge.km
              << " pack=" << r.packEdge.km << " ms=" << timer.elapsed()
              << std::endl;
    ensure(r.iceEdge.valid() && r.packEdge.valid(), "live edge");
  }
  timer.restart();
  auto box = ice->regions->distribution(150, 60, -145, 87);
  std::cout << "bbox " << box.totalKm2 << " " << box.marginalKm2 << " "
            << box.packKm2 << " " << timer.elapsed() << " ms" << std::endl;
  timer.restart();
  auto r = ice->regions->route({{174, 59}, {-162, 76}});
  std::cout << "real route " << r.totalKm << " " << r.marginalKm << " "
            << r.packKm << " " << timer.elapsed() << " ms" << std::endl;
  ensure(r.crossesIce() && r.packKm + r.marginalKm <= r.totalKm + .001,
         "real route totals");
}
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  GDALAllRegister();
  qputenv("PROJ_DATA", (app.applicationDirPath() + "/share/proj").toUtf8());
  qputenv("PROJ_NETWORK", "OFF");
  try {
    auto root = app.arguments().value(1);
    if (app.arguments().contains("--workbook")) {
      workbookTests(root);
      return 0;
    }
    dataTests(root);
    feedTests();
    spatialTests();
    if (argc > 2)
      liveData(root, app.arguments().at(2));
    return 0;
  } catch (const QString &e) {
    std::cerr << e.toStdString() << std::endl;
    return 1;
  }
}
