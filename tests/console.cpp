#include "console.h"
#include "geodesy.h"
#include <cmath>

using namespace borelis;
namespace {
void check(bool ok, const QString &what) {
  if (!ok)
    throw "Console check failed - " + what;
}
void flush() {
  QApplication::processEvents();
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
  QApplication::processEvents();
}
template <typename Predicate>
void waitFor(Predicate ready, const QString &what, int timeout = 5000) {
  QElapsedTimer t;
  t.start();
  while (!ready() && t.elapsed() < timeout) {
    flush();
    QThread::msleep(4);
  }
  check(ready(), what);
  flush();
}
void waitMs(int ms) {
  QElapsedTimer t;
  t.start();
  waitFor([&] { return t.elapsed() >= ms; }, "UI wait");
}
bool sameCamera(const Camera &a, const Camera &b) {
  return (a.center - b.center).manhattanLength() < 1.e-6 &&
         qAbs(a.zoom - b.zoom) < 1.e-8 &&
         qAbs(std::remainder(a.rotation - b.rotation, 360.)) < 1.e-7;
}
// Read the actual GL surface, without QPainter's labels and symbols. A
// round-trip using only Camera would not catch a sign or DPR error in GLSL.
void verifySurface(Situation &scene, QTextStream &out) {
  auto m = scene.map;
  const auto frame = m->chartFrame();
  const bool grid = m->gridVisible();
  m->setGrid(false);
  m->rotateBy(37);
  m->focus({-169., 71.}, 1.85);
  flush();
  auto image = m->grabFramebuffer();
  const auto dpr = m->devicePixelRatioF();
  check(image.size() == m->size() * dpr, "GL framebuffer scaling");
  const auto ice = m->hasIceLayer() ? m->iceData() : nullptr;
  int tested = 0, off = 0, boundary = 0, outside = 0;
  auto surface = [&](QPointF ll) {
    return scene.manager.onLand(ll) ? Zone::Land
           : ice && ice->regions    ? ice->regions->at(ll).zone
                                    : Zone::Outside;
  };
  std::array<int, 4> counts{};
  for (int y = int(frame.top()); y < frame.bottom(); y += 17) {
    for (int x = int(frame.left()); x < frame.right(); x += 17) {
      const QPoint pix = (QPointF(x, y) * dpr).toPoint();
      const QPointF pos = (QPointF(pix) + QPointF(.5, .5)) / dpr;
      const auto color = image.pixelColor(pix);
      const auto radius = QLineF(pos, frame.center()).length();
      if (radius > frame.width() * .5 + 2) {
        check(color.red() < 17 && color.green() < 20 && color.blue() < 21,
              "GL leakage beyond bezel");
        ++outside;
        continue;
      }
      if (radius > frame.width() * .5 - 2)
        continue;
      auto ll = m->coordinates(pos);
      check(ll.has_value(), "empty projection inside bezel");
      auto expected = surface(*ll);
      auto matches = [expected](QColor c) {
        auto near = [c](QColor base, int tolerance) {
          return qAbs(base.red() - c.red()) <= tolerance &&
                 qAbs(base.green() - c.green()) <= tolerance &&
                 qAbs(base.blue() - c.blue()) <= tolerance;
        };
        switch (expected) {
        case Zone::Land:
          return near("#3a474e", 3);
        case Zone::Pack:
          return near("#86abb9", 15);
        case Zone::Marginal:
          return near("#36798a", 3);
        case Zone::Outside:
          return near("#11344a", 17);
        }
        return false;
      };
      // MSAA and the coastline/ice-edge strokes can cover an entire
      // sample. Allow a single logical pixel around each candidate.
      bool found = matches(color);
      int reach = qCeil(dpr);
      for (int j = -reach; j <= reach && !found; ++j)
        for (int i = -reach; i <= reach && !found; ++i)
          found = matches(image.pixelColor(pix + QPoint(i, j)));
      ++tested;
      ++counts[int(expected)];
      if (!found) {
        // A subpixel island or narrow coastal sliver may only produce
        // blended pixels. Confirm that an actual source boundary is present.
        bool edge = false;
        for (int j = -1; j <= 1 && !edge; ++j)
          for (int i = -1; i <= 1 && !edge; ++i) {
            auto other = m->coordinates(pos + QPointF(i, j));
            edge = other && surface(*other) != expected;
          }
        if (edge)
          ++boundary;
        else if (++off < 6)
          out << "Interior mismatch " << positionText(*ll, 5) << " "
              << zoneName(expected) << " " << color.name() << Qt::endl;
      }
    }
  }
  out << "GL surface DPR " << dpr << " rotated 37 deg, samples " << tested
      << " (water/CT18/CT81/land " << counts[0] << "/" << counts[1] << "/"
      << counts[2] << "/" << counts[3] << "), boundary " << boundary
      << ", interior outliers " << off << ", exterior " << outside << Qt::endl;
  check(tested > 1200 && outside > 300 && counts[3] > 100 && off == 0,
        "GL vs source polygons");
  m->reset();
  m->setGrid(grid);
  flush();
}
} // namespace
void exerciseConsole(Console &desk, Situation &scene, const QString &folder,
                     QTextStream &out) {
  using C = Command;
  auto m = scene.map;
  auto host = scene.host;
  auto list = desk.targets;
  auto search = list->search;
  auto results = list->list;
  auto wait = [&] {
    waitFor([&] { return !desk.busy(); }, "finish animation");
  };
  auto grab = [&](const QString &name) {
    wait();
    flush();
    m->synchronize();
    check(host->grab().save(folder + "/" + name + ".png"), "save " + name);
  };
  auto at = [&](C key) {
    auto &d = desk.geometryModel();
    auto button = d.button(key);
    check(button != nullptr, "missing key " + QString::number(int(key)));
    return button->box.center() * d.scale;
  };
  auto marker = [&](QString id) {
    for (const auto &v : m->markers())
      if (v.id == id)
        return v;
    throw QString("not visible ") + id;
  };
  auto send = [&](QWidget *w, QEvent::Type type, QPointF pos,
                  Qt::MouseButton button, Qt::MouseButtons buttons,
                  Qt::KeyboardModifiers mods = Qt::NoModifier) {
    auto local = w->mapFrom(host, pos);
    QMouseEvent e(type, local, host->mapToGlobal(pos), button, buttons, mods);
    QApplication::sendEvent(w, &e);
  };
  auto press = [&](QWidget *w, QPointF pt, bool dbl = false,
                   Qt::KeyboardModifiers mods = Qt::NoModifier) {
    send(w, dbl ? QEvent::MouseButtonDblClick : QEvent::MouseButtonPress, pt,
         Qt::LeftButton, Qt::LeftButton, mods);
  };
  auto release = [&](QWidget *w, QPointF pt) {
    send(w, QEvent::MouseButtonRelease, pt, Qt::LeftButton, Qt::NoButton);
    flush();
  };
  auto click = [&](QPointF pos, bool dbl = false) {
    auto w = host->childAt(pos.toPoint());
    check(w, "widget at pointer");
    press(w, pos);
    release(w, pos);
    if (dbl) {
      press(w, pos, true);
      release(w, pos);
    }
  };
  auto action = [&](C key) {
    auto p = at(key);
    check(host->childAt(p.toPoint()) == &desk,
          "control covered " + QString::number(int(key)));
    click(p);
  };
  auto drag = [&](QPointF a, QPointF b,
                  Qt::KeyboardModifiers mods = Qt::NoModifier) {
    auto w = host->childAt(a.toPoint());
    check(w, "drag origin");
    press(w, a, false, mods);
    send(w, QEvent::MouseMove, b, Qt::NoButton, Qt::LeftButton, mods);
    release(w, b);
  };
  auto wheel = [&](QPointF p, int steps) {
    auto w = host->childAt(p.toPoint());
    check(w, "wheel target");
    QWheelEvent e(w->mapFrom(host, p), host->mapToGlobal(p), {},
                  QPoint(0, 120 * steps), Qt::NoButton, Qt::NoModifier,
                  Qt::NoScrollPhase, false);
    QApplication::sendEvent(w, &e);
    flush();
  };
  auto key = [&](int code, Qt::KeyboardModifiers mods = Qt::NoModifier,
                 QString value = {}) {
    auto w = QApplication::focusWidget();
    if (!w || w->window() != host)
      w = m;
    QKeyEvent e(QEvent::KeyPress, code, mods, value);
    QApplication::sendEvent(w, &e);
    flush();
  };
  auto rowAt = [&](int i) {
    auto idx = results->model()->index(i, 0);
    auto box = results->visualRect(idx);
    check(idx.isValid() && results->viewport()->rect().contains(box.center()),
          "visible list row");
    return results->viewport()->mapTo(host, box.center());
  };
  auto matrix = [&] {
    auto root = folder + "/matrix";
    QDir().mkpath(root);
    for (QSize size : {QSize(1600, 900), QSize(1440, 900), QSize(1200, 900),
                       QSize(2100, 900), QSize(1024, 768), QSize(1280, 720)}) {
      host->setFixedSize(size);
      desk.setWorld(false);
      desk.resetView();
      flush();
      check(host->size() == size && m->size() == size && desk.size() == size,
            QString("logical size %1x%2 got %3x%4 chart %5x%6")
                .arg(size.width())
                .arg(size.height())
                .arg(host->width())
                .arg(host->height())
                .arg(m->width())
                .arg(m->height()));
      QString prefix =
          QString("matrix/%1x%2-").arg(size.width()).arg(size.height());
      auto chart = m->chartFrame();
      grab(prefix + "polar");
      action(C::All);
      check(m->chartFrame() == chart && results->isVisible(),
            "list at " + prefix);
      m->rotateBy(-18.);
      grab(prefix + "list");
      click(rowAt(1));
      check(scene.page == Page::Detail && scene.current == "V002",
            "detail at " + prefix);
      grab(prefix + "detail");
      for (auto field : scene.panel->findChildren<QLabel *>("field"))
        if (field->isVisible())
          check(field->height() + 1 >= field->heightForWidth(field->width()),
                "cropped detail " + prefix + field->text());
      key(Qt::Key_H);
      check(desk.focused() && !scene.panel->isVisible(), "focus at " + prefix);
      grab(prefix + "focus");
      action(C::Overview);
      action(C::All);
      action(C::Switch);
      check(m->isWorld() && !scene.panel->isVisible(), "globe at " + prefix);
      grab(prefix + "world");
      action(C::WorldList);
      check(results->isVisible(), "world list at " + prefix);
      grab(prefix + "world-list");
      action(C::WorldTools);
      check(!results->isVisible(), "world tools only");
      grab(prefix + "world-tools");
      action(C::Switch);
      out << "PASS " << prefix << " at DPR " << m->devicePixelRatioF()
          << Qt::endl;
    }
  };
  desk.setAnimations(false);
  if (!QCoreApplication::arguments().contains("--exercise")) {
    matrix();
    return;
  }
  scene.commit(decodePacket(readPacket(":/targets.json")));
  desk.setWorld(true);
  m->reset();
  desk.setWorld(false);
  desk.resetView();
  flush();
  auto shape = m->chartFrame();
  auto buttonAtStart = at(C::Measure);
  check(shape.width() == 750 && shape.center() == QPointF(800, 450),
        "1600x900 reference scale");
  verifySurface(scene, out);
  check(list->count(C::All) == 17 && list->count(C::Distress) == 1 &&
            list->count(C::Resources) == 6 && list->count(C::Stations) == 4,
        "category counts");
  action(C::All);
  check(scene.page == Page::List && results->isVisible() &&
            results->model()->rowCount() == 17,
        "open list");
  check(m->chartFrame() == shape && at(C::Measure) == buttonAtStart,
        "accordion preserves bezel");
  m->rotateBy(-18);
  grab("list");
  m->rotateBy(18);
  auto yong = rowAt(1);
  click(yong);
  check(scene.page == Page::Detail && scene.current == "V002" &&
            scene.panel->isVisible() && !results->isVisible() &&
            list->group() == C::All,
        "select Yong Sheng in place");
  grab("yongsheng");
  action(C::All);
  check(!scene.panel->isVisible() && scene.page == Page::None &&
            m->selected == "V002",
        "collapse without deselect");
  action(C::Reset);
  auto anchor = shape.center() + QPointF(152, -130);
  auto ll = m->coordinates(anchor);
  check(bool(ll), "wheel anchor");
  for (int i = 0; i < 10; i++) {
    wheel(anchor, 1);
    check(m->chartFrame() == shape && at(C::Measure) == buttonAtStart,
          "wheel changed UI");
    check(QLineF(m->screenPoint(*ll), anchor).length() < .001, "anchor drift");
  }
  check(m->camera().zoom > 6., "ten wheel events");
  const auto polarPoint = [&](double deg) {
    auto &d = desk.geometryModel();
    return d.orbit(d.aperture + 21, deg) * d.scale;
  };
  auto cam = m->camera();
  drag(polarPoint(178), polarPoint(-178));
  check(qAbs(m->camera().rotation - 4.) < .001, "+/-180 ring increment");
  check(m->camera().zoom == cam.zoom && m->camera().center == cam.center,
        "ring drift");
  drag(polarPoint(-16), polarPoint(-69));
  check(qAbs(m->camera().rotation - 311.) < .001, "negative rotation");
  auto pt = m->coordinates(shape.center());
  drag(shape.center(), shape.center() + QPointF(70, 20));
  check(pt && QLineF(m->screenPoint(*pt), shape.center() + QPointF(70, 20))
                      .length() < .01,
        "inverse rotated pan");
  anchor = shape.center() + QPointF(-40, 60);
  ll = m->coordinates(anchor);
  wheel(anchor, 1);
  check(ll && QLineF(m->screenPoint(*ll), anchor).length() < .01,
        "rotated zoom");
  cam = m->camera();
  action(C::Zero);
  check(m->camera().center == cam.center && m->camera().zoom == cam.zoom &&
            m->camera().rotation == 0.,
        "orientation only");
  drag(shape.center() + QPointF(0, 120), shape.center() + QPointF(120, 0),
       Qt::ShiftModifier);
  check(qAbs(m->camera().rotation - 270.) < .01, "shift rotation");
  key(Qt::Key_Home);
  drag(shape.center() + QPointF(120, 0), shape.center() + QPointF(0, 120));
  check(qAbs(m->camera().rotation - 90.) < .01, "overview rotation");
  key(Qt::Key_Left);
  check(m->camera().rotation == 85., "key rotate");
  key(Qt::Key_Right);
  for (const auto &v : m->markers()) {
    auto target = scene.manager.find(v.id);
    auto round = m->coordinates(v.anchor);
    check(round && distanceKm(*round, target->state.ll) < .0001 &&
              m->hit(v.pixel) == v.id,
          "rotated pick " + v.id);
    if (!target->fixed()) {
      auto ahead = advanceKm(*round, target->state.heading, .05);
      auto v2 = m->screenPoint(ahead) - v.anchor;
      auto angle = qRadiansToDegrees(std::atan2(v2.x(), -v2.y()));
      check(std::abs(std::remainder(m->symbolAngle(*target) - angle, 360.)) <
                .05,
            "rotated heading");
    }
  }
  click(marker("V002").pixel, true);
  check(!desk.focused() && m->selected == "V002" &&
            m->camera().rotation == 90. && m->camera().zoom >= 5,
        "target double-click");
  cam = m->camera();
  auto blank = shape.center() + QPointF(17, -117);
  check(m->hit(blank).isEmpty(), "blank pointer for focus");
  click(blank, true);
  check(desk.focused() && sameCamera(m->camera(), cam) &&
            m->selected == "V002" && m->chartFrame().width() > shape.width(),
        "enter focus");
  grab("focus");
  scene.layerChanged(m->iceData());
  scene.acceptJson(
      R"({"version":1,"mode":"patch","utc":"2026-12-14T00:00:01Z","targets":[{"id":"V002","speedKn":0.1}]})");
  flush();
  check(desk.focused() && sameCamera(m->camera(), cam) &&
            !scene.panel->isVisible() && scene.current == "V002",
        "background updates preserve focus");
  click(blank, true);
  check(!desk.focused() && sameCamera(m->camera(), cam) &&
            m->chartFrame() == shape && scene.panel->isVisible() &&
            scene.current == "V002",
        "exit focus");
  action(C::Switch);
  check(m->isWorld() && !list->isVisible(), "switch to globe");
  check(m->camera().rotation == 0. && m->camera().zoom == 1. &&
            m->selected == "V002",
        "independent globe");
  wheel(m->chartFrame().center(), 3);
  auto globe = m->camera();
  action(C::WorldTools);
  check(desk.geometryModel().state.rightPane, "open world tools");
  scene.layerChanged(m->iceData());
  flush();
  check(desk.geometryModel().state.rightPane && !scene.panel->isVisible(),
        "ice refresh preserves open world tools");
  action(C::Grid);
  check(!m->gridVisible(), "toggle grid");
  action(C::WorldTools);
  action(C::Switch);
  check(!m->isWorld() && sameCamera(m->camera(), cam) &&
            m->selected == "V002" && !m->gridVisible(),
        "return to polar");
  action(C::Grid);
  key(Qt::Key_2);
  check(m->isWorld() && sameCamera(m->camera(), globe),
        "world camera restored");
  key(Qt::Key_Home);
  key(Qt::Key_1);
  key(Qt::Key_Home);
  out << "PASS dial / accordion / 10 zoom steps / rotation / pan / heading / "
         "focus / camera restore"
      << Qt::endl;
  key(Qt::Key_F, Qt::ControlModifier);
  check(search->isVisible() && host->focusWidget() == search, "Ctrl+F focus");
  auto type = [&](QString s) {
    for (auto c : s)
      key(c.unicode(), Qt::NoModifier, QString(c));
  };
  type("R001");
  check(search->text() == "R001" && results->model()->rowCount() == 1 &&
            !m->isWorld(),
        "R001 / shortcuts");
  key(Qt::Key_Return);
  check(scene.current == "V003" && scene.page == Page::Detail, "R001 alias");
  key(Qt::Key_Escape);
  check(scene.page == Page::List && search->text() == "R001", "restore query");
  action(C::Distress);
  check(list->group() == C::Distress && search->text().isEmpty() &&
            results->model()->rowCount() == 1,
        "distress category");
  click(rowAt(0));
  check(scene.current == "V002" && list->group() == C::Distress,
        "distress details");
  auto back = scene.panel->findChild<QPushButton *>("back");
  check(back, "back arrow");
  click(back->mapTo(host, back->rect().center()));
  check(scene.page == Page::List && list->group() == C::Distress,
        "back to distress");
  action(C::All);
  auto location = m->camera();
  auto bar = results->verticalScrollBar();
  auto first = rowAt(1);
  wheel(first, -1);
  check(bar->value() > 0 && sameCamera(location, m->camera()),
        "list wheel only");
  drag(rowAt(3), rowAt(1));
  auto before = bar->value();
  check(before > 90 && sameCamera(location, m->camera()) &&
            scene.page == Page::List,
        "list swipe");
  click(rowAt(results->indexAt({6, 12}).row() + 2));
  key(Qt::Key_Escape);
  check(bar->value() == before, "restore scroll after details");
  key(Qt::Key_F, Qt::ControlModifier);
  search->setText("V0");
  wheel(rowAt(1), -1);
  before = bar->value();
  search->setCursorPosition(1);
  auto update =
      R"({"version":1,"mode":"patch","utc":"2026-12-14T00:00:01Z","targets":[{"id":"V005","distress":{"utc":"2026-12-14T00:00:00Z","emergency":"演练","risks":"测试"}}]})";
  auto currentRow = QPersistentModelIndex(results->model()->index(3, 0));
  scene.acceptJson(update);
  flush();
  check(list->count(C::Distress) == 2 && list->count(C::All) == 17 &&
            currentRow.isValid() &&
            currentRow.data(Qt::UserRole).toString() == "V004" &&
            bar->value() == before && search->cursorPosition() == 1 &&
            search->text() == "V0" && host->focusWidget() == search,
        "patch preserves model / cursor / focus / scroll");
  search->setText("no such target");
  check(results->model()->rowCount() == 0, "empty search");
  grab("empty");
  action(C::Distress);
  check(results->model()->rowCount() == 2, "second distress");
  grab("distress");
  action(C::Distress);
  scene.commit(decodePacket(readPacket(":/targets.json")));
  desk.resetView();
  flush();
  auto center = m->chartFrame().center();
  wheel(at(C::All), -1);
  check(desk.geometryModel().state.leftRow == 1, "left wheel");
  drag(at(C::Resources), at(C::Resources) + QPointF(0, -60));
  check(desk.geometryModel().state.leftRow == 2, "category drag");
  action(C::LeftDown);
  action(C::Participants);
  check(list->group() == C::Participants && results->model()->rowCount() == 0,
        "empty participants");
  scene.toggleParticipant("V003");
  flush();
  check(results->model()->rowCount() == 1 && list->count(C::Participants) == 1,
        "participant update");
  scene.toggleParticipant("V003");
  action(C::Participants);
  for (int i = 0; i < 3; i++)
    action(C::LeftUp);
  wheel(at(C::Measure), -1);
  check(desk.geometryModel().state.rightRow == 1 &&
            desk.geometryModel().button(C::Clear) &&
            !desk.geometryModel().button(C::Own) && m->camera().zoom == 1,
        "tools wheel advances one pair");
  drag(at(C::Grid), at(C::Grid) + QPointF(0, 65));
  check(desk.geometryModel().state.rightRow == 0, "tool drag");
  action(C::Names);
  check(!m->namesVisible() && marker("V001").caption.isEmpty(), "hide labels");
  action(C::Names);
  action(C::Symbols);
  check(!m->showTargets && m->markers().isEmpty(), "hide symbols");
  action(C::Symbols);
  action(C::Own);
  check(m->selected == "V001" && m->camera().zoom == 7, "own ship");
  action(C::Reset);
  out << "PASS R001 / distress / IDs / live filter + scroll / empty / menus / "
         "toggles"
      << Qt::endl;
  m->rotateBy(37.);
  action(C::Measure);
  click(center + QPointF(115, 15));
  click(center + QPointF(10, 137), true);
  check(!m->editingTool && scene.page == Page::Measure && !desk.focused() &&
            m->points.size() == 2 && !scene.panel->get("distance").isEmpty(),
        "measure beats double-click");
  key(Qt::Key_Escape);
  action(C::IceLayer);
  action(C::Ice);
  check(m->editingTool && !m->iceEnabled(), "independent ice visibility");
  auto probe = m->screenPoint({-169.6, 66.6});
  click(probe, true);
  check(!m->iceEnabled() && scene.page == Page::Point && !desk.focused() &&
            m->probe && distanceKm(*m->probe, {-169.6, 66.6}) < .0001,
        "rotated query on hidden layer");
  if (const auto a = m->iceData()) {
    waitFor([&] { return scene.panel->get("zone") != "查询中…"; },
            "async query");
    check(scene.panel->get("zone") == zoneName(a->regions->at(*m->probe).zone),
          "rotated real polygon result");
  }
  action(C::IceLayer);
  key(Qt::Key_Escape);
  action(C::RightDown);
  action(C::Coordinates);
  click(center + QPointF(65, 62), true);
  check(!desk.focused() && m->probe && !m->message().isEmpty(),
        "pickup beats double-click");
  grab("coordinate");
  action(C::Clear);
  action(C::RightDown);
  action(C::Route);
  click(center + QPointF(-70, -140));
  click(center + QPointF(-20, -130), true);
  check(!m->editingTool && scene.page == Page::Route && !desk.focused() &&
            m->points.size() == 2,
        "route priority");
  action(C::Area);
  click(center + QPointF(-92, 30));
  click(center + QPointF(102, 40), true);
  check(!m->editingTool && scene.page == Page::Area && !desk.focused(),
        "box priority");
  key(Qt::Key_Escape);
  action(C::RightDown);
  action(C::RightDown);
  grab("more");
  for (auto c : {C::More, C::Data}) {
    action(c);
    auto menu =
        host->findChild<QMenu *>(c == C::More ? "moreTools" : "mapData");
    check(menu && menu->isVisible() && menu->actions().size() >= 8,
          "tools/data menu");
    menu->hide();
    flush();
  }
  for (int i = 0; i < 4; i++)
    action(C::RightUp);
  key(Qt::Key_Home);
  auto stamp = scene.manager.snapshot().utcMs;
  action(C::Rate);
  check(scene.multiplier == 300 && !scene.running() &&
            scene.manager.snapshot().utcMs == stamp,
        "rate hit isolated");
  action(C::Play);
  waitFor([&] { return scene.manager.snapshot().utcMs > stamp; }, "run clock");
  stamp = scene.manager.snapshot().utcMs;
  action(C::Rate);
  check(scene.multiplier == 600 && scene.running() &&
            scene.manager.snapshot().utcMs >= stamp,
        "rate continuity");
  action(C::Switch);
  waitMs(160);
  action(C::Play);
  check(!scene.running() && scene.manager.snapshot().utcMs > stamp,
        "projection + pause");
  stamp = scene.manager.snapshot().utcMs;
  action(C::Switch);
  waitMs(170);
  check(stamp == scene.manager.snapshot().utcMs, "paused timer");
  scene.setSpeed(60);
  scene.commit(decodePacket(readPacket(":/targets.json")));
  desk.resetView();
  out << "PASS tool priorities / real ice / menu access / clock + rate + "
         "projection continuity"
      << Qt::endl;
  if (!QCoreApplication::arguments().contains("--no-animations")) {
    desk.setAnimations(true);
    action(C::All);
    waitMs(76);
    auto partial = desk.geometryModel().state.open;
    check(partial > 0 && partial < 1., "panel mid-animation");
    action(C::All);
    waitMs(42);
    check(desk.geometryModel().state.open <= partial + .05, "panel reverses");
    action(C::All);
    wait();
    check(results->isVisible(), "reopen");
    action(C::Distress);
    waitMs(45);
    action(C::Resources);
    wait();
    check(list->group() == C::Resources && results->isVisible(),
          "retarget accordion");
    action(C::Resources);
    wait();
    wheel(at(C::Measure), -1);
    waitMs(38);
    wheel(at(C::Grid), 1);
    wait();
    check(desk.geometryModel().state.rightScroll == 0, "rapid tools reversal");
    key(Qt::Key_H);
    waitMs(80);
    partial = desk.geometryModel().state.focus;
    check(partial > 0 && partial < 1., "partial focus");
    key(Qt::Key_H);
    waitMs(45);
    key(Qt::Key_H);
    wait();
    check(desk.focused(), "focus retarget");
    action(C::Overview);
    wait();
    check(!desk.focused() && m->chartFrame() == shape, "restore bezel");
    desk.setAnimations(false);
    out << "PASS animated interrupts / reversal / repeated input" << Qt::endl;
  }
  waitMs(200);
  auto staticFrames = m->frames;
  waitMs(320);
  check(m->frames == staticFrames, "unexpected idle GL redraw");
  out << "PASS static render idle" << Qt::endl;
  if (QCoreApplication::arguments().contains("--matrix"))
    matrix();
}
