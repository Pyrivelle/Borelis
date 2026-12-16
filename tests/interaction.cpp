#include "geodesy.h"
#include "situation.h"
using namespace borelis;
namespace {
void require(bool ok, QString what) {
  if (!ok)
    throw "UI check failed - " + what;
}
void events() {
  QApplication::processEvents();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  QApplication::processEvents();
}
template <class Fn> void until(Fn condition, QString name) {
  QElapsedTimer elapsed;
  elapsed.start();
  while (!condition() && elapsed.elapsed() < 6000) {
    events();
    QThread::msleep(5);
  }
  require(condition(), name);
}
} // namespace
void exercise(Situation &scene, const QString &folder, QTextStream &out) {
  auto m = scene.map;
  auto host = scene.host;
  auto panel = scene.panel;
  auto &manager = scene.manager;
  auto sample = [&](QString file) {
    events();
    m->synchronize();
    require(host->grab().save(folder + "/" + file + ".png"),
            "screen grab " + file);
  };
  auto marker = [&](QString id) {
    for (auto x : m->markers())
      if (x.id == id)
        return x;
    throw QString("Target not in viewport ") + id;
  };
  auto mouse = [&](QEvent::Type event, QPointF xy, Qt::MouseButton button,
                   Qt::MouseButtons buttons) {
    QMouseEvent e(event, xy, m->mapToGlobal(xy), button, buttons,
                  Qt::NoModifier);
    QApplication::sendEvent(m, &e);
  };
  auto click = [&](QPointF p, bool second = false) {
    mouse(second ? QEvent::MouseButtonDblClick : QEvent::MouseButtonPress, p,
          Qt::LeftButton, Qt::LeftButton);
    mouse(QEvent::MouseButtonRelease, p, Qt::LeftButton, Qt::NoButton);
    events();
  };
  auto right = [&](QPointF p) {
    mouse(QEvent::MouseButtonPress, p, Qt::RightButton, Qt::RightButton);
    mouse(QEvent::MouseButtonRelease, p, Qt::RightButton, Qt::NoButton);
    events();
  };
  auto position = [&](QString id) { return manager.find(id)->state.ll; };
  auto envReady = [&]() {
    until(
        [&] {
          return !panel->get("zone").isEmpty() &&
                 panel->get("zone") != "查询中…";
        },
        "environment update");
  };
  auto checkLayout = [&] {
    auto marks = m->markers();
    int captions = 0;
    for (auto &x : marks) {
      auto ll = m->coordinates(x.anchor);
      require(ll && distanceKm(*ll, position(x.id)) < .0001,
              "projection " + x.id);
      require(m->hit(x.pixel) == x.id, "pick displaced icon " + x.id);
      auto target = manager.find(x.id);
      if (!target->fixed()) {
        auto next = advanceKm(target->state.ll, target->state.heading, .05);
        auto delta = m->screenPoint(next) - x.anchor;
        auto az = qRadiansToDegrees(std::atan2(delta.x(), -delta.y()));
        require(std::abs(std::remainder(m->symbolAngle(*target) - az, 360.)) <
                    .05,
                "symbol heading " + x.id);
      }
      if (x.label.isEmpty())
        continue;
      captions++;
      for (auto &y : marks) {
        if (x.id != y.id)
          require(!x.label.intersects(y.label), "label collision");
        require(!x.label.contains(y.pixel), "obscured icon");
      }
    }
    out << "Layout " << (m->isWorld() ? "world" : "polar") << " "
        << marks.size() << " markers " << captions << " captions" << Qt::endl;
  };
  events();
  checkLayout();
  auto p = marker("V001").pixel;
  mouse(QEvent::MouseMove, p, Qt::NoButton, Qt::NoButton);
  until([&] { return m->hoveredId() == "V001"; }, "hover");
  sample("hover");
  p = marker("V002").pixel;
  click(p);
  until([&] { return scene.page == Page::Detail; },
        "native single click interval");
  require(scene.page == Page::Detail && panel->isVisible() &&
              m->selected == "V002",
          "single click");
  envReady();
  if (auto a = m->iceData())
    require(panel->get("zone") ==
                zoneName(a->regions->at(position("V002")).zone),
            "ice at ship");
  out << "V002 " << panel->get("zone") << " ice edge " << panel->get("edge")
      << " pack edge " << panel->get("pack") << Qt::endl;
  p = marker("V002").pixel;
  click(p);
  click(p, true);
  envReady();
  require(m->camera().zoom >= 5 && m->selected == "V002", "double click");
  sample("detail");
  checkLayout();
  if (m->iceData()) {
    auto edge = panel->findChild<QPushButton *>("iceGuides");
    require(edge && edge->isEnabled(), "ice boundary toggle");
    edge->click();
    events();
    require(m->showGuides && m->guides && m->guides->ice.valid(),
            "ice boundary draw");
    sample("edges");
    edge->click();
    scene.locate("V002");
    events();
  }
  right(marker("V002").pixel);
  auto menu = host->findChild<QMenu *>("targetContext");
  require(menu && menu->isVisible() && menu->actions().size() > 9,
          "context menu");
  QAction *nearby = nullptr;
  for (auto a : menu->actions())
    if (a->text().contains("附近"))
      nearby = a;
  require(nearby, "nearby action");
  menu->hide();
  nearby->trigger();
  events();
  require(scene.page == Page::Nearby && !m->highlighted.isEmpty(),
          "nearby resources");
  sample("nearby");
  auto unknown =
      scene.highlightIds({"V003", "R001", "R003", "v009", "missing"});
  require(unknown == QStringList{"missing"} &&
              m->highlighted == QSet<QString>{"V003", "V009", "R003"},
          "match aliases and unknown IDs");
  for (const auto &id : m->highlighted)
    require(!marker(id).id.isEmpty(), "frame matched resources");
  sample("matches");
  scene.select("V002");
  scene.switchProjection(true);
  events();
  require(m->isWorld() && m->selected == "V002" &&
              m->hit(marker("V002").pixel) == "V002",
          "selection on world map");
  checkLayout();
  sample("selected-world");
  scene.switchProjection(false);
  events();
  require(m->selected == "V002", "selection on polar map");
  scene.openList();
  sample("targets");
  auto search = host->findChild<QLineEdit *>("search");
  require(search, "search field");
  for (auto c : QString("R001")) {
    QKeyEvent press(QEvent::KeyPress, c.unicode(), Qt::NoModifier, QString(c));
    QApplication::sendEvent(search, &press);
  }
  require(search->text() == "R001" && !m->isWorld(), "ID search input");
  QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
  QApplication::sendEvent(search, &enter);
  events();
  envReady();
  require(m->selected == "V003" && manager.find("R001") == manager.find("V003"),
          "select by resource ID");
  sample("rescue");
  scene.select("R003", true);
  envReady();
  sample("aircraft");
  scene.select("S002", true);
  sample("station");
  scene.select("V010", true);
  events();
  require(m->isWorld() && m->selected == "V010",
          "south automatic world projection");
  scene.switchProjection(false);
  events();
  require(!m->inDomain(position("V010")) && !m->prompt.isEmpty() &&
              m->selected == "V010",
          "object beyond 60 degrees");
  out << "PASS hover / selection / double click / context / search / both "
         "projections"
      << Qt::endl;

  scene.select("V002", true);
  events();
  scene.beginTool(Tool::Measure, "V002");
  events();
  click(marker("V003").pixel);
  require(!panel->get("distance").isEmpty(), "point-to-target distance");
  sample("measure");
  scene.beginTool(Tool::Route);
  m->focus({-169, 68}, 3);
  events();
  auto chartPoint = [&](QPointF ll) {
    auto xy = m->screenPoint(ll);
    require(m->rect().contains(xy.toPoint()), "test position not on chart");
    return xy;
  };
  click(chartPoint({-167.5, 62.1}));
  click(chartPoint({-173, 66}));
  right(chartPoint({-173, 66}));
  require(m->points.size() == 1, "route undo");
  click(chartPoint({-168.6, 65.85}));
  click(chartPoint({-170.8, 69.8}));
  p = chartPoint({179., 74.7});
  click(p);
  click(p, true);
  require(!m->editingTool && m->points.size() == 4, "route complete");
  if (m->iceData()) {
    until([&] { return panel->get("crosses") != "计算中…"; }, "route query");
    out << "Route total " << panel->get("length") << " marginal "
        << panel->get("marginal") << " pack " << panel->get("pack") << " rest "
        << panel->get("rest") << Qt::endl;
    require(!m->routeParts.isEmpty() && !panel->get("pack").isEmpty() &&
                panel->get("pack") != "—",
            "route metrics");
  }
  sample("route");
  scene.beginTool(Tool::Box);
  click(chartPoint({176, 64}));
  click(chartPoint({-157, 74}));
  require(!m->editingTool && (!m->iceData() || !panel->get("area").isEmpty()),
          "area result");
  sample("area");
  scene.cancelTool();
  events();
  require(!panel->isVisible() && !m->editingTool, "collapse");
  if (auto a = m->iceData()) {
    bool found = false;
    for (double lat = 70; lat < 78 && !found; lat += .41) {
      QPointF ll(-172., lat);
      if (a->regions->at(ll).zone == Zone::Outside || manager.onLand(ll) ||
          !m->hit(chartPoint(ll)).isEmpty())
        continue;
      click(chartPoint(ll));
      envReady();
      require(scene.page == Page::Point && m->probe.has_value(),
              "ice polygon click");
      sample("ice");
      found = true;
    }
    out << "Ice polygon in sample region " << (found ? "selected" : "absent")
        << Qt::endl;
  }
  scene.select("V001", true);
  scene.follow("V001");
  scene.toggleTrail("V001");
  auto old = position("V001");
  auto patch = readPacket(":/test/update.json");
  scene.acceptJson(patch);
  scene.acceptJson(patch);
  events();
  envReady();
  require(m->selected == "V001" && m->following == "V001" &&
              manager.find("V001")->track.size() == 2 &&
              position("V001") != old &&
              manager.find("V009")->rescue.task == "前往现场",
          "JSON update and retry");
  require(encodeSnapshot(scene.db.load()) == encodeSnapshot(manager.snapshot()),
          "JSON persisted");
  auto also =
      R"({"version":1,"mode":"patch","utc":"2026-12-14T00:11:00Z","targets":[{"id":"V001","rescue":{"id":"R017","stationId":"S004","task":"待命","services":"医疗","rangeKm":500,"iceMeters":1,"capacity":20},"distress":{"utc":"2026-12-14T00:10:01Z","emergency":"演练","risks":"动力不足"}}]})";
  scene.acceptJson(also);
  envReady();
  require(manager.all().size() == 17 &&
              manager.find("V001") == manager.find("R017") &&
              m->viewer.roles(*manager.find("V001")).size() == 4,
          "multiple roles on same ship");
  sample("roles");
  scene.acceptJson(
      R"({"version":1,"mode":"patch","utc":"2026-12-14T00:12:00Z","targets":[{"id":"V001","rescue":null,"distress":null}]})");
  bool dialogChecked = false;
  QTimer::singleShot(0, host, [&] {
    auto d = qobject_cast<QDialog *>(QApplication::activeModalWidget());
    if (!d)
      return;
    auto example = d->findChild<QPushButton *>("example");
    auto ok = d->findChild<QPushButton *>("apply");
    auto edit = d->findChild<QPlainTextEdit *>("packet");
    auto issue = d->findChild<QLabel *>("validation");
    if (!example || !ok || !edit || !issue || ok->isEnabled()) {
      d->reject();
      return;
    }
    edit->setPlainText("[]");
    QTimer::singleShot(350, d, [&, d, ok, example, edit, issue] {
      if (ok->isEnabled() || issue->text().isEmpty()) {
        d->reject();
        return;
      }
      edit->clear();
      example->click();
      QTimer::singleShot(400, d, [&, d, ok] {
        if (!ok->isEnabled()) {
          d->reject();
          return;
        }
        dialogChecked = d->grab().save(folder + "/json.png");
        ok->click();
      });
    });
  });
  scene.jsonDialog();
  events();
  require(dialogChecked && manager.find("V001")->state.heading == 54 &&
              m->selected == "V001",
          "JSON paste dialog / invalid data / example / apply");
  scene.acceptJson(
      R"({"version":1,"mode":"patch","utc":"2026-12-14T00:12:02Z","targets":[{"id":"V003","link":"在线"}]})");
  require(m->following == "V001" && m->selected == "V001",
          "updates to other targets must preserve focus");
  scene.toggleParticipant("V001");
  auto fixed = position("V003");
  scene.step(3600000);
  envReady();
  require(position("V003") == fixed &&
              manager.find("V001")->track.size() >= 120,
          "participant filtering");
  require(QLineF(m->screenPoint(position("V001")),
                 QPointF(m->width() / 2., m->height() / 2.))
                  .length() < 1.,
          "follow movement");
  sample("tracking");
  scene.setRunning(true);
  auto tick = manager.snapshot().utcMs;
  until([&] { return manager.snapshot().utcMs > tick; }, "live timer");
  scene.setRunning(false);
  auto pan = marker("V001").pixel;
  mouse(QEvent::MouseButtonPress, pan, Qt::LeftButton, Qt::LeftButton);
  mouse(QEvent::MouseMove, pan + QPointF(45, 36), Qt::NoButton, Qt::LeftButton);
  mouse(QEvent::MouseButtonRelease, pan + QPointF(45, 36), Qt::LeftButton,
        Qt::NoButton);
  require(m->following.isEmpty() && m->selected == "V001",
          "panning releases tracking without changing selection");
  scene.history("V001");
  sample("tracks");
  require(scene.db.load().objects["V001"].track.size() ==
              manager.find("V001")->track.size(),
          "track checkpoint");
  scene.collapse();
  events();
  require(!panel->isVisible() && m->selected == "V001",
          "fold without losing selection");
  out << "PASS distance / route / area / JSON patch / retry / 4 roles / "
         "simulation / tracking / SQLite"
      << Qt::endl;
}
