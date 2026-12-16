#include "console.h"
#include "geodesy.h"
#include "shipdeck.h"

using namespace borelis;
using namespace borelis::ship;
namespace {
using C = Command;
using P = SheetPage;
void check(bool ok, QString label) {
  if (!ok)
    throw QString("Ship check failed - ") + label;
}
void flush() {
  QApplication::processEvents();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  QApplication::processEvents();
}
void waitUntil(std::function<bool()> ready, QString what, int timeout = 4500) {
  QElapsedTimer t;
  t.start();
  while (!ready() && t.elapsed() < timeout) {
    flush();
    QThread::msleep(5);
  }
  check(ready(), what);
  flush();
}
void waitMs(int ms) {
  QElapsedTimer t;
  t.start();
  waitUntil([&] { return t.elapsed() >= ms; }, "timer");
}
bool same(const Camera &a, const Camera &b) {
  return (a.center - b.center).manhattanLength() < 1.e-6 &&
         qAbs(a.zoom - b.zoom) < 1.e-7 && qAbs(a.rotation - b.rotation) < 1.e-7;
}
void verifyRadio() {
  Target missing;
  missing.state.knots = qQNaN();
  missing.state.ll = {qQNaN(), 0};
  auto unknown = FirstReport::capture(missing, 1);
  check(!unknown.ll && !unknown.knots && !unknown.crew &&
            unknown.body().count("待核实") == 5 &&
            unknown.body().count("待补充") == 2,
        "unknown data stays unknown");
  LocalRadio r;
  r.setAll(false);
  Message m;
  m.id = 1;
  check(r.submit(m, 1) && !r.submit(m, 1) && !r.delivered(1),
        "duplicate message or premature receipt");
  m.id = 2;
  check(r.submit(m, 1) && r.queued() == 2, "offline submissions");
  r.setAvailable(Channel::Vdes, true);
  r.pump(500);
  check(r.delivered(2) && !r.delivered(2) && !r.delivered(99) && r.delivered(1),
        "out-of-order delivery");
  r.setAll(true);
  r.pump(2600);
  check(r.history().size() == 2 && r.find(1)->via == Channel::Vdes &&
            r.find(2)->delivery == Delivery::Delivered,
        "actual link fixed");
  r.setAvailable(Channel::Beidou, false);
  check(r.active() == Channel::Iridium, "automatic link failover");
}
void verifyExpanded(Situation &scene, QTextStream &out) {
  auto m = scene.map;
  auto prev = m->gridVisible();
  m->setGrid(false);
  flush();
  auto image = m->grabFramebuffer();
  double dpr = m->devicePixelRatioF();
  int count = 0, land = 0, bad = 0, coast = 0;
  for (int y = 3; y < m->height(); y += 23)
    for (int x = 3; x < m->width(); x += 23) {
      auto pixel = (QPointF(x, y) * dpr).toPoint();
      auto pos = (QPointF(pixel) + QPointF(.5, .5)) / dpr;
      auto ll = m->coordinates(pos);
      check(ll && m->chartClip().contains(pos) && m->inDomain(*ll),
            "full viewport no artificial edge");
      check(QLineF(m->screenPoint(*ll), pos).length() < .01, "focus inverse");
      if (ll->y() > 59.)
        continue;
      ++count;
      if (!scene.manager.onLand(*ll))
        continue;
      ++land;
      bool ok = false;
      for (int j = -2; j <= 2 && !ok; j++)
        for (int i = -2; i <= 2 && !ok; i++) {
          auto at = pixel + QPoint(i, j);
          if (!image.rect().contains(at))
            continue;
          auto color = image.pixelColor(at);
          ok = qAbs(color.red() - 58) < 4 && qAbs(color.green() - 71) < 4 &&
               qAbs(color.blue() - 78) < 4;
        }
      if (!ok) {
        // Thin coastal slivers can be covered by coastline strokes or
        // MSAA. Only classify them as shore if the source changes nearby.
        bool shoreline = false;
        for (int j = -1; j <= 1 && !shoreline; ++j)
          for (int i = -1; i <= 1 && !shoreline; ++i) {
            auto nearby = m->coordinates(pos + QPointF(i, j) / dpr);
            shoreline = nearby && !scene.manager.onLand(*nearby);
          }
        if (shoreline)
          ++coast;
        else {
          ++bad;
          if (bad <= 6)
            out << "Interior land mismatch " << positionText(*ll, 5) << " "
                << image.pixelColor(pixel).name() << Qt::endl;
        }
      }
    }
  out << "Full frame south of 59N " << count << " samples, source land " << land
      << " coastline " << coast << " interior GL outliers " << bad << Qt::endl;
  check(count > 250 && land > 100 && bad == 0, "land beyond old rim");
  m->setGrid(prev);
  flush();
}
} // namespace
void exerciseShip(Console &desk, Situation &scene, const QString &folder,
                  QTextStream &out) {
  auto host = scene.host;
  auto m = scene.map;
  auto deck = desk.deck;
  auto &x = deck->exercise;
  auto &scenario = x.scenario;
  auto a = scenario.requests[0].id, b = scenario.requests[1].id;
  const auto initial = encodeSnapshot(scene.manager.snapshot()),
             db = encodeSnapshot(scene.db.load());
  auto key = [&](int code, Qt::KeyboardModifiers mod = Qt::NoModifier,
                 QString value = {}) {
    auto receiver = host->focusWidget();
    if (!receiver)
      receiver = m;
    QKeyEvent e(QEvent::KeyPress, code, mod, value);
    QApplication::sendEvent(receiver, &e);
    flush();
  };
  auto click = [&](QPointF pt, bool twice = false) {
    auto receiver = host->childAt(pt.toPoint());
    check(receiver, "no child at pointer");
    auto send = [&](QEvent::Type type) {
      QMouseEvent e(type, receiver->mapFrom(host, pt), host->mapToGlobal(pt),
                    Qt::LeftButton,
                    type == QEvent::MouseButtonRelease ? Qt::NoButton
                                                       : Qt::LeftButton,
                    Qt::NoModifier);
      QApplication::sendEvent(receiver, &e);
    };
    send(QEvent::MouseButtonPress);
    send(QEvent::MouseButtonRelease);
    if (twice) {
      send(QEvent::MouseButtonDblClick);
      send(QEvent::MouseButtonRelease);
    }
    flush();
  };
  auto tap = [&](QString name) {
    // Input follows the actual paint event. The Windows backing store may
    // defer composing a child for a frame after its mask or page changes.
    waitUntil([&] { return deck->point(name).x() > 0; },
              "not painted " + name + " " +
                  QString::number(int(deck->leftPage())) + "/" +
                  QString::number(int(deck->rightPage())),
              1400);
    auto pt = deck->point(name);
    check(pt.x() > 0, "missing deck key " + name + " " +
                          QString::number(int(deck->leftPage())) + "/" +
                          QString::number(int(deck->rightPage())));
    check(host->childAt(pt.toPoint()) == deck, "covered deck key " + name);
    click(pt);
  };
  auto action = [&](C command) {
    flush();
    auto &d = desk.geometryModel();
    auto button = d.button(command);
    auto label = QString::number(int(command));
    check(button && button->enabled, "missing control " + label);
    auto pt = button->box.center() * d.scale;
    check(host->childAt(pt.toPoint()) == &desk && d.hit(pt) &&
              d.hit(pt)->key == command,
          "covered control " + label);
    click(pt);
  };
  auto grab = [&](QString name) {
    flush();
    m->synchronize();
    check(host->grab().save(folder + "/" + name + ".png"), "save " + name);
    flush();
  };
  auto job = [&](QString id) -> const Request & {
    auto j = x.book().request(id);
    check(j, "missing job " + id);
    return *j;
  };
  auto msg = [&](MessageId id) -> const Message & {
    auto q = x.book().radio.find(id);
    check(q, "missing packet");
    return *q;
  };
  auto row = [&](MessageId id) { tap("msg" + QString::number(id)); };
  auto marker = [&](QString id) {
    for (auto &v : m->markers())
      if (v.id == id)
        return v.pixel;
    throw QString("marker missing ") + id;
  };
  auto event = [&]() -> const Incident & {
    check(x.book().incident(), "no alarm");
    return *x.book().incident();
  };
  auto reset = [&] {
    if (deck->rightPage() != P::Demo)
      key(Qt::Key_D);
    tap("resetDemo");
    tap("confirm");
    check(x.book().requests.isEmpty() && x.book().events.isEmpty() &&
              x.book().task.isEmpty(),
          "reset");
    m->dismissNotice();
  };
  auto seen = [&](MessageKind kind) {
    int n = 0;
    for (auto &q : x.book().radio.history())
      n += q.kind == kind;
    return n;
  };
  auto checkButtons = [&] {
    const auto &d = desk.geometryModel();
    for (auto &button : d.buttons) {
      if (!button.enabled || button.opacity < .9)
        continue;
      auto pos = button.box.center() * d.scale;
      check(host->childAt(pos.toPoint()) == &desk,
            "dial masked " + QString::number(int(button.key)));
    }
    check(host->childAt(m->chartFrame().center().toPoint()) == m,
          "chart center occluded");
    for (auto id : {"comm", "sos", "risk", "self"}) {
      auto pt = deck->point(id);
      check(pt.x() > 0 && host->childAt(pt.toPoint()) == deck,
            QString("corner masked ") + id);
    }
  };
  out << "Borelis v" << QCoreApplication::applicationVersion()
      << " native workflow with temporary SQLite" << Qt::endl;
  if (QCoreApplication::arguments().contains("--ship-views")) {
    desk.setAnimations(true);
    auto settle = [&] {
      waitUntil([&] { return !desk.busy(); }, "animation settle");
    };
    if (!scene.sampleMode())
      deck->sample(true);
    check(scene.sampleMode(), "sample startup");
    host->setFixedSize(1280, 720);
    settle();
    checkButtons();
    action(C::Demo);
    settle();
    tap("shore");
    settle();
    check(x.book().pending() == 1 && m->camera().zoom == 1, "animated receipt");
    grab("incoming");
    tap("readCard");
    settle();
    waitUntil(
        [&] { return msg(job(a).receipt).delivery == Delivery::Delivered; },
        "read receipt");
    grab("request");
    tap("accept");
    settle();
    check(desk.geometryModel().button(C::Task) && x.book().task == a,
          "animated accept");
    grab("accepted");
    tap("comm");
    settle();
    row(job(a).answer);
    grab("answer");
    tap("closeRight");
    settle();
    action(C::Reset);
    tap("sos");
    settle();
    action(C::Checklist);
    settle();
    tap("check0");
    tap("append");
    tap("cause1");
    tap("cause7");
    tap("need2");
    waitUntil(
        [&] { return msg(event().first).delivery == Delivery::Delivered; },
        "delivery at high DPI");
    grab("supplement");
    checkButtons();
    tap("saveEdit");
    check(event().revisions.size() == 1 && x.book().progress() == "等待接警",
          "animated supplement");
    tap("finish");
    tap("confirm");
    settle();
    key(Qt::Key_H);
    settle();
    verifyExpanded(scene, out);
    grab("focus");
    action(C::Overview);
    settle();
    check(!desk.focused() && !m->fullChart(), "animated return");
    out << "PASS animated sample, single request + answer, report and focus"
        << Qt::endl;
    return;
  }
  verifyRadio();
  check(!scene.sampleMode(), "start on real dataset");
  grab("normal");
  action(C::Demo);
  check(deck->rightPage() == P::Demo, "clock entrance");
  grab("demo");
  tap("sample");
  check(scene.sampleMode() && x.own() && x.own()->id == scenario.own,
        "isolated built-in example");
  const auto snapshot = encodeSnapshot(scene.manager.snapshot());
  const auto risk = scenario.scores;
  checkButtons();
  grab("sample");
  auto frame = m->chartFrame();
  auto pt = m->screenPoint({120, 70});
  check(qAbs(pt.x() - frame.center().x()) < .01 && pt.y() > frame.center().y(),
        "120E at six");
  key(Qt::Key_K);
  check(x.book().unread() == 1 && x.book().pending() == 1 &&
            desk.geometryModel().state.card,
        "incoming");
  checkButtons();
  grab("incoming");
  tap("laterCard");
  check(x.book().unread() == 1 && !job(a).read(), "postpone unopened");
  key(Qt::Key_J);
  tap("laterCard");
  check(x.book().unread() == 2 && x.book().pending() == 2 &&
            m->distressed(*x.counterpart(1)) && !x.counterpart(1)->distress() &&
            desk.targets->contains(C::Distress, x.counterpart(1)->id),
        "two incoming overlays");
  tap("comm");
  row(job(a).original);
  check(deck->leftPage() == P::Job && x.book().unread() == 1 &&
            x.book().pending() == 2 && seen(MessageKind::ReadReceipt) == 1,
        "read one");
  auto nm = distanceKm(x.own()->state.ll, x.counterpart(0)->state.ll) / 1.852;
  auto estimate = x.estimate(job(a));
  check(estimate.nauticalMiles && qAbs(*estimate.nauticalMiles - nm) < 1e-6 &&
            estimate.minutes == qRound(60 * nm / x.own()->state.knots),
        "ETA");
  check(m->hit(marker(x.own()->id)) == x.own()->id &&
            m->hit(marker(job(a).target)) == job(a).target,
        "paired marks");
  out << "Two requests, unread " << x.book().unread() << ", pending "
      << x.book().pending() << ", " << estimate.distance() << "  "
      << estimate.duration() << Qt::endl;
  tap("later");
  key(Qt::Key_M);
  grab("inbox");
  row(job(a).original);
  check(seen(MessageKind::ReadReceipt) == 1 &&
            msg(job(a).receipt).recipient == scenario.shore,
        "one receipt");
  waitUntil([&] { return msg(job(a).receipt).delivery == Delivery::Delivered; },
            "receipt");
  grab("request");
  tap("original");
  check(deck->rightPage() == P::Packet, "inbound original");
  grab("original");
  tap("closeRight");
  tap("accept");
  check(x.book().task == a && seen(MessageKind::Answer) == 1 &&
            !x.decide(a, true) && msg(job(a).answer).recipient == job(a).from &&
            msg(job(a).answer).body.contains(estimate.duration()) &&
            desk.geometryModel().button(C::Task) &&
            !desk.geometryModel().state.alarm &&
            deck->leftPage() == P::Closed && !desk.geometryModel().state.card,
        "accepted stays in navigation");
  grab("accepted");
  checkButtons();
  action(C::Task);
  tap("viewReply");
  grab("reply");
  tap("closeLeft");
  tap("return");
  row(job(b).original);
  check(deck->point("accept").x() < 0 && !x.decide(b, true),
        "single acceptance");
  tap("deny");
  check(deck->point("denyConfirm").x() < 0, "no default reason");
  tap("reason0");
  tap("reconsider");
  check(job(b).pending() && !job(b).answer, "cancel refusal");
  tap("deny");
  tap("reason3");
  grab("decline");
  tap("denyConfirm");
  check(job(b).decision == Decision::Declined &&
            job(b).reason == reasons.at(3) &&
            msg(job(b).answer).recipient == x.counterpart(1)->name &&
            x.book().pending() == 0 && x.book().unread() == 0 &&
            x.book().task == a && seen(MessageKind::Answer) == 2,
        "declined to sender");
  check(!m->distressed(*x.counterpart(1)) &&
            !desk.targets->contains(C::Distress, x.counterpart(1)->id),
        "direct alert removed");
  key(Qt::Key_M);
  grab("log");
  tap("older");
  tap("newer");
  tap("closeRight");
  check(encodeSnapshot(scene.manager.snapshot()) == snapshot,
        "request data unchanged");
  out << "PASS accept + decline, one read each, decisions, two counterparties, "
         "task and counts"
      << Qt::endl;
  scene.setOwn(x.counterpart(1)->id);
  flush();
  check(x.book().task.isEmpty() && !x.book().incident() &&
            seen(MessageKind::Answer) == 0,
        "other own identity");
  scene.setOwn(scenario.own);
  scene.collapse();
  flush();
  check(x.book().task == a, "restore own identity");
  scene.select(job(a).target);
  flush();
  tap("sos");
  check(job(a).decision == Decision::Interrupted &&
            msg(job(a).interruption).recipient == scenario.shore &&
            msg(event().first).owner == scenario.own &&
            x.book().task.isEmpty() && !x.acknowledge(),
        "alarm preempts own task");
  tap("finish");
  tap("confirm");
  check(!x.book().incident() && x.book().task.isEmpty() &&
            x.book().events.size() == 1 &&
            job(a).decision == Decision::Interrupted &&
            encodeSnapshot(scene.manager.snapshot()) == snapshot,
        "archive and no task restore");
  out << "PASS owner change, alarm despite other selected, task interrupted, "
         "archive"
      << Qt::endl;
  reset();
  key(Qt::Key_K);
  tap("laterCard");
  tap("network");
  tap("channel2");
  tap("toggleOne");
  check(!x.book().radio.online(), "single link down");
  tap("records");
  row(job(a).original);
  tap("accept");
  check(x.book().radio.queued() == 2 && msg(job(a).answer).via == Channel::None,
        "offline receipt and answer");
  grab("queued");
  tap("network");
  tap("channel3");
  check(x.book().radio.active() == Channel::Iridium &&
            x.book().radio.queued() == 0 &&
            msg(job(a).receipt).via == Channel::Iridium &&
            msg(job(a).answer).via == Channel::Iridium &&
            msg(job(a).original).via == Channel::Beidou,
        "actual channel after reconnect");
  grab("network");
  auto n = x.book().radio.history().size();
  key(Qt::Key_K);
  check(x.book().radio.history().size() == n &&
            seen(MessageKind::Answer) == 1 && x.book().task == a,
        "replay");
  waitUntil([&] { return msg(job(a).answer).delivery == Delivery::Delivered; },
            "answer delivery");
  out << "PASS queued offline, one flush over Iridium, replay and out of order "
         "receipts"
      << Qt::endl;
  reset();
  desk.resetView();
  flush();
  tap("network");
  tap("toggleOne");
  tap("closeRight");
  tap("sos");
  tap("sos");
  auto first = event().first;
  auto frozen = msg(first).body;
  check(x.book().events.size() == 1 && seen(MessageKind::FirstReport) == 1 &&
            frozen.count("待补充") == 2 && frozen.contains(x.own()->name) &&
            frozen.contains(positionText(x.own()->state.ll, 5)) &&
            event().snapshot.owner == scenario.own &&
            event().snapshot.crew == x.own()->crew &&
            event().snapshot.utc == msg(first).utc &&
            frozen.contains(speedText(x.own()->state.knots)) &&
            event().revisions.isEmpty(),
        "immutable empty first report");
  tap("first");
  grab("first");
  tap("return");
  action(C::Checklist);
  tap("check0");
  tap("append");
  check(event().done.contains(0) && deck->point("saveEdit").x() < 0,
        "empty supplemental");
  tap("cause1");
  tap("cause7");
  tap("need2");
  checkButtons();
  grab("supplement-offline");
  tap("saveEdit");
  check(x.book().radio.queued() == 2 && event().latest().causes.size() == 2 &&
            event().latest().needs.size() == 1,
        "queue supplement");
  check(!x.acknowledge(), "no acknowledgment while offline");
  tap("network");
  tap("toggleOne");
  tap("closeRight");
  tap("sos");
  waitUntil([&] { return msg(first).delivery == Delivery::Delivered; },
            "first report delivered");
  tap("append");
  tap("need1");
  grab("supplement");
  tap("saveEdit");
  check(event().revisions.size() == 2 && event().first == first &&
            msg(first).body == frozen && !event().acknowledged,
        "second revision");
  auto last = event().latest().message;
  check(first < event().revisions.first().message &&
            event().revisions.first().message < last &&
            msg(first).correlation == msg(last).correlation &&
            msg(first).due <= msg(last).due,
        "chronological resend");
  waitUntil([&] { return msg(last).delivery == Delivery::Delivered; },
            "revision delivery");
  check(!event().acknowledged && x.book().progress() == "等待接警",
        "delivery distinct from acknowledgment");
  grab("progress");
  tap("ack");
  check(event().acknowledged && !x.acknowledge(), "manual ack");
  grab("acknowledged");
  tap("records");
  grab("reports");
  tap("closeRight");
  tap("sos");
  tap("finish");
  tap("confirm");
  check(!x.book().incident() && !desk.geometryModel().state.alarm &&
            !x.book().events.isEmpty() &&
            encodeSnapshot(scene.manager.snapshot()) == snapshot &&
            risk == scenario.scores,
        "archive without altering source");
  tap("sos");
  check(event().first != first && event().done.isEmpty() &&
            event().revisions.isEmpty() &&
            msg(event().first).body.count("待补充") == 2,
        "fresh case");
  tap("append");
  check(deck->point("saveEdit").x() < 0, "new blank selections");
  tap("cause0");
  tap("saveEdit");
  check(event().latest().needs.isEmpty() && event().latest().causes.size() == 1,
        "one group only");
  out << "PASS one first report, ordered revisions, delivery waits for "
         "separate acknowledgment, archive + fresh case"
      << Qt::endl;
  auto stable = msg(event().first).body;
  const auto originalPosition = x.own()->state.ll;
  const auto originalSpeed = x.own()->state.knots;
  QJsonObject update{
      {"id", scenario.own}, {"lon", -171.1}, {"lat", 67.15}, {"speedKn", 0}};
  auto patch = [&](QJsonObject obj) {
    auto when = QDateTime::fromMSecsSinceEpoch(
        scene.manager.snapshot().utcMs + 60000, QTimeZone::UTC);
    QJsonObject json{{"version", 1},
                     {"mode", "patch"},
                     {"utc", when.toString(Qt::ISODate)},
                     {"targets", QJsonArray{obj}}};
    scene.acceptJson(QJsonDocument(json).toJson(QJsonDocument::Compact));
    flush();
  };
  patch(update);
  check(msg(event().first).body == stable && x.own()->state.knots == 0 &&
            event().snapshot.ll == originalPosition &&
            event().snapshot.knots == originalSpeed &&
            x.own()->state.ll == QPointF(-171.1, 67.15),
        "live patch does not rewrite history");
  reset();
  key(Qt::Key_K);
  tap("readCard");
  check(x.estimate(job(a)).nauticalMiles && !x.estimate(job(a)).minutes &&
            x.estimate(job(a)).duration() == "待核实",
        "zero speed");
  tap("closeLeft");
  reset();
  auto ship = scenario.own;
  auto source = scenario.example().objects.value(ship);
  patch({{"id", ship},
         {"lon", source.state.ll.x()},
         {"lat", source.state.ll.y()},
         {"speedKn", source.state.knots}});
  desk.resetView();
  flush();
  key(Qt::Key_F, Qt::ControlModifier);
  check(host->focusWidget() == desk.targets->search, "search focus");
  key(Qt::Key_K, Qt::NoModifier, "k");
  check(x.book().requests.isEmpty() &&
            desk.targets->search->text().contains("k"),
        "ignore input shortcut");
  auto cam = m->camera();
  auto selected = m->selected;
  deck->simulate(0);
  flush();
  check(host->focusWidget() == desk.targets->search &&
            m->selected == selected && same(cam, m->camera()),
        "search + incoming");
  tap("laterCard");
  scene.collapse();
  flush();
  action(C::Measure);
  auto center = frame.center();
  click(center + QPointF(-95, 82));
  check(m->editingTool && m->points.size() == 1, "measurement start");
  auto points = m->points;
  cam = m->camera();
  key(Qt::Key_J);
  check(m->editingTool && points == m->points && same(cam, m->camera()),
        "incoming during measure");
  grab("measure-request");
  tap("readCard");
  check(points == m->points && m->editingTool && same(cam, m->camera()),
        "view while measuring");
  tap("pair");
  check(points == m->points && m->editingTool && !same(cam, m->camera()),
        "explicit fit during measurement");
  tap("closeLeft");
  key(Qt::Key_Escape);
  reset();
  desk.resetView();
  flush();
  scene.beginTool(Tool::Route);
  flush();
  click(center + QPointF(-50, 65));
  key(Qt::Key_K);
  tap("readCard");
  check(m->tool == Tool::Route && m->points.size() == 1, "route retained");
  tap("closeLeft");
  click(center + QPointF(65, 80), true);
  check(!desk.focused() && !m->editingTool && scene.page == Page::Route,
        "route finish takes precedence");
  scene.clearSelection();
  reset();
  out << "PASS patch, frozen first report, invalid speed, focus of edit, "
         "measure and route priorities"
      << Qt::endl;
  m->reset();
  m->rotateBy(37.);
  flush();
  auto symbol = marker(ship);
  check(m->hit(symbol) == ship &&
            distanceKm(*m->coordinates(m->screenPoint(x.own()->state.ll)),
                       x.own()->state.ll) < .001,
        "rotated hit/inverse");
  auto delta =
      m->screenPoint(advanceKm(x.own()->state.ll, x.own()->state.heading, .1)) -
      m->screenPoint(x.own()->state.ll);
  auto angle = qRadiansToDegrees(std::atan2(delta.x(), -delta.y()));
  check(std::abs(std::remainder(m->symbolAngle(*x.own()) - angle, 360.)) < .01,
        "projected heading");
  click(symbol, true);
  check(m->selected == ship && !desk.focused() && m->camera().zoom >= 5,
        "double click target");
  auto empty = center + QPointF(70, -105);
  check(m->hit(empty).isEmpty(), "blank focus spot");
  cam = m->camera();
  click(empty, true);
  check(m->fullChart() && desk.focused() && m->selected == ship &&
            same(cam, m->camera()),
        "focus preserves camera");
  auto inside = center + QPointF(-121, -141);
  check(m->hit(inside).isEmpty(), "blank restore spot");
  click(inside, true);
  check(!m->fullChart() && !desk.focused() && m->selected == ship &&
            same(cam, m->camera()) && m->chartFrame() == frame,
        "return preserves selection");
  action(C::Zero);
  check(m->camera().rotation == 0 && m->camera().zoom == cam.zoom &&
            m->camera().center == cam.center,
        "zero reset");
  desk.resetView();
  flush();
  click(center + QPointF(-93, -68), true);
  check(desk.focused() && m->fullChart(), "double click full view");
  verifyExpanded(scene, out);
  grab("focus");
  auto edge = QPointF(45, m->height() * .5);
  auto ll = m->coordinates(edge);
  check(ll && ll->y() < 60, "expanded geographic extent");
  m->zoomAt(2., edge);
  flush();
  auto expanded = m->camera();
  check(QLineF(m->screenPoint(*ll), edge).length() < .01 &&
            m->coordinates(edge) &&
            distanceKm(*m->coordinates(edge), *ll) < .001,
        "expanded zoom anchor");
  key(Qt::Key_Escape);
  check(!desk.focused() && same(expanded, m->camera()) &&
            m->coordinates(center),
        "keep expanded center at normal bezel");
  key(Qt::Key_H);
  check(same(expanded, m->camera()) &&
            QLineF(m->screenPoint(*ll), edge).length() < .01,
        "recover expanded cursor anchor");
  m->reset();
  flush();
  auto other = x.counterpart(1)->id;
  patch({{"id", other}, {"lon", ll->x()}, {"lat", ll->y()}});
  check(m->hit(marker(other)) == other, "pick south of old rim");
  key(Qt::Key_Escape);
  check(!desk.focused() && !m->inDomain(*ll), "overview clipping");
  key(Qt::Key_H);
  click(marker(other), true);
  check(m->isWorld() && m->selected == other && m->camera().zoom >= 5.,
        "locate expanded target");
  scene.clearSelection();
  desk.setWorld(false);
  if (desk.focused())
    desk.focusView(false);
  desk.resetView();
  flush();
  scene.select(other);
  cam = m->camera();
  key(Qt::Key_J);
  check(scene.page == Page::Detail && m->selected == other &&
            same(m->camera(), cam) &&
            scene.panel->get("exercise") == scenario.requests[1].cause &&
            !x.counterpart(1)->distress(),
        "already open details update");
  scene.collapse();
  reset();
  desk.resetView();
  m->rotateBy(68);
  flush();
  cam = m->camera();
  action(C::Switch);
  check(m->isWorld() && !desk.focused(), "world switch");
  grab("world");
  tap("comm");
  check(deck->rightPage() == P::Log, "world compact log");
  grab("world-log");
  tap("closeRight");
  action(C::Switch);
  check(!m->isWorld() && same(cam, m->camera()), "independent polar camera");
  desk.resetView();
  flush();
  out << "PASS 120E orientation, heading, rotated picking, double clicks, full "
         "window and world"
      << Qt::endl;
  tap("risk");
  tap("network");
  grab("risk");
  tap("closeLeft");
  tap("closeRight");
  tap("self");
  grab("profile");
  tap("closeLeft");
  for (auto size : {QSize(1280, 720), QSize(1024, 768), QSize(1440, 900),
                    QSize(1920, 1080), QSize(1600, 900)}) {
    host->setFixedSize(size);
    flush();
    auto original = m->chartFrame();
    checkButtons();
    key(Qt::Key_K);
    checkButtons();
    tap("readCard");
    checkButtons();
    if (size.width() == 1280 || size.width() == 1024)
      grab("request-" + QString::number(size.width()));
    tap("closeLeft");
    tap("sos");
    action(C::Checklist);
    tap("append");
    tap("cause1");
    tap("cause7");
    tap("need2");
    checkButtons();
    check(m->chartFrame() == original && deck->point("saveEdit").x() > 0,
          "stable dual sheets");
    if (size.width() == 1024)
      grab("report-1024");
    tap("saveEdit");
    tap("finish");
    tap("confirm");
    reset();
    desk.resetView();
    flush();
    out << "PASS layout " << size.width() << "x" << size.height() << Qt::endl;
  }
  desk.setAnimations(true);
  auto settle = [&] {
    waitUntil([&] { return !desk.busy(); }, "finish animations");
  };
  tap("risk");
  waitMs(40);
  tap("self");
  key(Qt::Key_Escape);
  waitMs(25);
  tap("risk");
  settle();
  check(deck->leftPage() == P::Risk && deck->point("locate").x() > 0,
        "reverse panel");
  tap("closeLeft");
  key(Qt::Key_K);
  waitMs(45);
  key(Qt::Key_M);
  settle();
  check(deck->rightPage() == P::Log && !desk.geometryModel().state.card,
        "incoming interrupted by log");
  row(job(a).original);
  settle();
  tap("later");
  settle();
  desk.focusView(true);
  waitMs(75);
  desk.focusView(false);
  settle();
  check(!m->fullChart() && !desk.focused() && m->chartFrame() == frame,
        "reverse focus");
  desk.setAnimations(false);
  key(Qt::Key_D);
  tap("sample");
  check(!scene.sampleMode() &&
            encodeSnapshot(scene.manager.snapshot()) == initial &&
            encodeSnapshot(scene.db.load()) == db,
        "restore real snapshot and stored data");
  m->dismissNotice();
  m->clearHover();
  flush();
  auto frames = m->frames;
  waitMs(275);
  check(m->frames == frames, "static GPU idle");
  out << "PASS panel and focus interruptions, temporary dataset, original "
         "SQLite, idle GL"
      << Qt::endl;
  out << "PASS Borelis v" << QCoreApplication::applicationVersion() << Qt::endl;
}
