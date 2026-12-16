#include "shipdeck.h"
#include "console.h"
#include <QtWidgets>

namespace borelis {
using P = SheetPage;
using namespace ship;
ShipDeck::ShipDeck(QWidget *host, Console &c, Situation &s)
    : QWidget(host), exercise(s.manager, s.map->viewer), desk(c), scene(s),
      map(s.map) {
  setObjectName("shipDeck");
  setAttribute(Qt::WA_NoSystemBackground);
  setMouseTracking(true);
  setFocusPolicy(Qt::NoFocus);
  for (Slide *v : std::array<Slide *, 3>{&lhs, &rhs, &notice}) {
    v->tween.setEasingCurve(QEasingCurve::OutCubic);
    connect(&v->tween, &QVariantAnimation::valueChanged, this,
            [this, v](const QVariant &x) {
              v->value = x.toDouble();
              arrange();
            });
    connect(&v->tween, &QVariantAnimation::finished, this,
            [this] { refresh(); });
  }
  exercise.onDelivery = [this] { update(); };
}
bool ShipDeck::busy() const {
  return lhs.tween.state() == QAbstractAnimation::Running ||
         rhs.tween.state() == QAbstractAnimation::Running ||
         notice.tween.state() == QAbstractAnimation::Running;
}
void ShipDeck::endAnimations() {
  for (Slide *v : std::array<Slide *, 3>{&lhs, &rhs, &notice})
    if (v->tween.state() == QAbstractAnimation::Running)
      v->tween.setCurrentTime(v->tween.duration());
}
void ShipDeck::slide(Slide &s, bool show) {
  if (s.goal == show)
    return;
  s.goal = show;
  s.tween.stop();
  if (!desk.transitions.animations() || s.value == double(show)) {
    s.value = double(show);
    return;
  }
  const auto from = s.value;
  QSignalBlocker block(s.tween);
  s.tween.setDuration(std::max(
      70, qRound(std::abs(double(show) - from) * (&s == &notice ? 250 : 200))));
  s.tween.setStartValue(from);
  s.tween.setEndValue(double(show));
  s.tween.start();
}
void ShipDeck::setPage(Side &side, P next) {
  side.page = next;
  if (next != P::Closed)
    side.displayed = next;
  slide(side, next != P::Closed);
  hot.clear();
  pressed.clear();
  hits.clear();
}
void ShipDeck::open(Side &side, P page) {
  if (page != P::Closed) {
    if (desk.focused())
      desk.focusView(false);
    if (&side == &lhs && !map->editingTool && scene.page != Page::None)
      scene.collapse();
    if (map->isWorld()) {
      if (&side == &lhs)
        desk.transitions.state.leftPane = false;
      else
        desk.transitions.state.rightPane = false;
    }
  }
  setPage(side, page);
  refresh();
}
void ShipDeck::closeSide(bool left) {
  auto &side = left ? lhs : rhs;
  if (side.page != P::Closed)
    open(side, P::Closed);
}
bool ShipDeck::back() {
  if (rhs.page == P::Packet)
    open(rhs, packetBack);
  else if (rhs.page == P::End || rhs.page == P::Supplement)
    open(rhs, P::Progress);
  else if (rhs.page == P::Reset)
    open(rhs, P::Demo);
  else if (rhs.page != P::Closed)
    closeSide(false);
  else if (lhs.page == P::Decline)
    open(lhs, P::Job);
  else if (lhs.page != P::Closed)
    closeSide(true);
  else if (!card.isEmpty()) {
    card.clear();
    refresh();
  } else
    return false;
  return true;
}
void ShipDeck::sync() {
  if (exercise.switchOwner(scene.sampleMode())) {
    reading.clear();
    card.clear();
    displayedCard.clear();
    packet = 0;
    firstRow = packetOffset = 0;
    for (Side *s : {&lhs, &rhs}) {
      s->page = s->displayed = P::Closed;
      s->tween.stop();
      s->goal = false;
      s->value = 0;
    }
    notice.tween.stop();
    notice.goal = false;
    notice.value = 0;
    hits.clear();
    hot.clear();
    pressed.clear();
  }
  refresh();
}
void ShipDeck::marks() {
  const auto &book = exercise.book();
  QHash<QString, QString> alerts;
  for (const auto &j : book.requests)
    if (j.pending() || book.task == j.id)
      alerts.insert(j.target, j.cause);
  if (auto e = book.incident())
    alerts.insert(map->viewer.ownShip, choices(e->latest().causes));
  auto j = book.request(
      lhs.page == P::Job || lhs.page == P::Decline ? reading : book.task);
  QString link = j ? j->target : QString();
  bool assisting = j && j->decision == Decision::Accepted;
  if (map->exerciseAlerts == alerts && map->shipLink == link &&
      map->assisting == assisting)
    return;
  auto affected = alerts.keys();
  bool newAlert =
      std::any_of(affected.cbegin(), affected.cend(), [this](const auto &id) {
        return !map->exerciseAlerts.contains(id);
      });
  affected.append(map->exerciseAlerts.keys());
  affected.removeDuplicates();
  affected.removeIf([this](auto &id) { return !scene.manager.find(id); });
  map->exerciseAlerts = std::move(alerts);
  map->shipLink = link;
  map->assisting = assisting;
  if (!affected.isEmpty())
    desk.targets->refresh(affected, false);
  if (affected.contains(scene.current))
    scene.refreshDetails(false);
  map->changed(newAlert);
}
void ShipDeck::refresh() {
  auto &t = desk.transitions;
  auto &s = t.state;
  auto &b = exercise.book();
  bool alarm = b.incident() != nullptr, task = !b.task.isEmpty();
  if (alarm != s.alarm || task != s.task) {
    s.alarm = alarm;
    s.task = task;
    t.resetMenus();
    if (scene.page != Page::None) {
      int index = s.leftMenu().indexOf(desk.group);
      s.leftScroll = s.leftRow = std::max(0, index - 3);
      t.expand(index);
    }
  }
  s.leftSheet = lhs.goal || lhs.value > 0;
  s.rightSheet = rhs.goal || rhs.value > 0;
  auto j = b.request(card);
  if (j)
    displayedCard = card;
  slide(notice,
        j && j->pending() && !j->read() && !s.rightSheet && !s.world && !alarm);
  s.card = notice.goal || notice.value > 0;
  if (s.rightRow > s.rows(ZoneUI::Right))
    t.scroll(ZoneUI::Right, s.rows(ZoneUI::Right));
  marks();
  desk.relayout();
}

// All dimensions are in the same design units as Dial. The widget mask
// excludes the chart, the bezel, and every unused gap between cards.
void ShipDeck::arrange() {
  const auto &d = desk.dial;
  if (!d.w)
    return;
  setGeometry(desk.geometry());
  QRegion region;
  auto include = [&](QRectF box, bool cut = true) {
    if (box.isEmpty())
      return;
    auto px = d.toPixels(box);
    if (cut) {
      QTransform tr;
      tr.scale(d.scale, d.scale);
      auto poly = tr.map(shipart::slab(box)).toFillPolygon().toPolygon();
      QRegion shape(poly);
      region += shape;
      for (auto delta :
           {QPoint(0, 1), QPoint(0, -1), QPoint(1, 0), QPoint(-1, 0)})
        region += shape.translated(delta);
    } else
      region += px.adjusted(-1, -1, 1, 1).toAlignedRect();
  };
  compact = d.state.world || d.state.focus > .5;
  if (!compact) {
    auto m = std::min(464., d.x - d.r), w = std::min(320., m - 44);
    auto x = d.x - d.r - (m + w) * .5, r = d.w - x - w;
    auto u = d.y - 444, v = d.y + 338;
    riskBox = {x, u, w, 106};
    sosBox = {r, u, w, 106};
    shipBox = {x, v, w, 106};
    commBox = {r, v, w, 106};
    include(riskBox);
    include(sosBox);
    include(shipBox);
    include(commBox);
    noticeBox = {r, v - 188 + (1 - notice.value) * 26, w, 176};
    if (notice.value > 0)
      include(noticeBox);
  } else {
    double left = 14, top = 98;
    if (d.state.world && d.state.focus <= .5) {
      top = d.y + std::max(d.frameH + 32, 395.);
      left = d.x - std::min(330., d.frameW - 190);
    }
    commBox = {left, top - 20, 162, 40};
    sosBox = {d.w - left - 168, top - 20, 168, 40};
    include(commBox, false);
    include(sosBox, false);
  }
  auto sheet = [&](int dir, double amount) -> QRectF {
    if (amount <= 0 || d.state.focus > .5)
      return {};
    double w = std::min(336., d.x - d.r - 65),
           x = dir < 0 ? d.x - d.r - w - 52 : d.x + d.r + 52, y = d.y - 302,
           h = 604;
    if (d.state.world) {
      x = dir < 0 ? 20 : d.w - w - 20;
      y = d.y - std::min(293., d.frameH - 18);
      h = std::min(585., d.frameH * 2 - 95);
    }
    QRectF box{x + dir * (1 - amount) * 42, y, w, h};
    include(box);
    return box;
  };
  leftBox = sheet(-1, lhs.value);
  rightBox = sheet(1, rhs.value);
  if (region != mask())
    setMask(region);
  setVisible(!region.isEmpty());
  update();
}
void ShipDeck::paintEvent(QPaintEvent *) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  p.setRenderHint(QPainter::TextAntialiasing);
  p.scale(desk.dial.scale, desk.dial.scale);
  hits.clear();
  live = true;
  if (compact)
    drawCompact(p);
  else {
    drawHeader(p);
    if (notice.value > 0)
      drawNotice(p);
  }
  if (!leftBox.isEmpty())
    drawSheet(p, true);
  if (!rightBox.isEmpty())
    drawSheet(p, false);
}
bool ShipDeck::hit(QPainter &p, const QString &key, const QPainterPath &path,
                   QString hint) {
  if (!live)
    return false;
  hits.append({key, p.worldTransform().map(path), std::move(hint)});
  return key == hot || key == pressed;
}
bool ShipDeck::hit(QPainter &p, const QString &key, QRectF rect, QString hint) {
  QPainterPath path;
  path.addRect(rect);
  return hit(p, key, path, std::move(hint));
}
const ShipDeck::Hit *ShipDeck::at(QPointF pos) const {
  for (auto it = hits.crbegin(); it != hits.crend(); ++it)
    if (it->path.contains(pos))
      return &*it;
  return nullptr;
}
QPointF ShipDeck::point(const QString &key) const {
  for (const auto &h : hits)
    if (h.key == key)
      return h.path.boundingRect().center();
  return {-1, -1};
}
void ShipDeck::mouseMoveEvent(QMouseEvent *e) {
  auto h = at(e->position());
  QString key = h ? h->key : QString();
  if (hot != key) {
    hot = key;
    setCursor(h ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
  }
  if ((e->position() - down).manhattanLength() >=
      QApplication::startDragDistance())
    pressed.clear();
}
void ShipDeck::leaveEvent(QEvent *) {
  hot.clear();
  unsetCursor();
  update();
}
void ShipDeck::mousePressEvent(QMouseEvent *e) {
  pressed.clear();
  if (e->button() != Qt::LeftButton)
    return;
  down = e->position();
  if (auto h = at(down))
    pressed = h->key;
  update();
}
void ShipDeck::mouseReleaseEvent(QMouseEvent *e) {
  auto key = std::exchange(pressed, QString());
  auto h = at(e->position());
  if (e->button() == Qt::LeftButton && h && h->key == key &&
      (e->position() - down).manhattanLength() <
          QApplication::startDragDistance()) {
    map->setFocus();
    act(key);
  }
  update();
}
void ShipDeck::wheelEvent(QWheelEvent *e) {
  if (rightBox.contains(e->position() / desk.dial.scale)) {
    auto dy =
        e->angleDelta().isNull() ? e->pixelDelta().y() : e->angleDelta().y();
    if (dy)
      moveLog(dy < 0 ? 1 : -1);
  }
  e->accept();
}
bool ShipDeck::event(QEvent *e) {
  if (e->type() == QEvent::ToolTip) {
    auto help = static_cast<QHelpEvent *>(e);
    auto h = at(help->pos());
    if (h && !h->hint.isEmpty())
      QToolTip::showText(help->globalPos(), h->hint, this);
    else
      QToolTip::hideText();
    return true;
  }
  if (e->type() == QEvent::UngrabMouse || e->type() == QEvent::WindowDeactivate)
    pressed.clear();
  return QWidget::event(e);
}
} // namespace borelis
