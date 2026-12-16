#include "console.h"
#include "shipdeck.h"
#include <cmath>
namespace borelis {
using C = Command;
void Console::endPress() {
  pressed = C::None;
  dragZone = ZoneUI::Single;
  moved = forwarding = false;
}
bool Console::event(QEvent *e) {
  if (e->type() == QEvent::ToolTip) {
    auto help = static_cast<QHelpEvent *>(e);
    auto button = dial.hit(help->pos());
    auto tip = button ? tooltip(button->key) : QString();
    if (!tip.isEmpty())
      QToolTip::showText(help->globalPos(), tip, this);
    else
      QToolTip::hideText();
    return true;
  }
  if (e->type() == QEvent::UngrabMouse)
    endPress();
  return QWidget::event(e);
}
void Console::mapHover(QPointF pos) {
  auto pt = pos - map->chartFrame().center();
  auto angle = map->onRing(pos) || map->rotating()
                   ? qRadiansToDegrees(std::atan2(pt.y(), pt.x()))
                   : qQNaN();
  if (std::isfinite(angle) || std::isfinite(ringAngle)) {
    ringAngle = angle;
    if (map->viewChanged)
      map->viewChanged();
  }
}
bool Console::eventFilter(QObject *object, QEvent *e) {
  if (object == scene.host && e->type() == QEvent::WindowDeactivate) {
    endPress();
    map->cancelGesture();
    mapHover(QPointF(-1, -1));
    hot = C::None;
    update();
  }
  if (e->type() == QEvent::KeyPress) {
    auto w = qobject_cast<QWidget *>(object);
    auto key = static_cast<QKeyEvent *>(e);
    if (w == targets->search && key->key() != Qt::Key_Escape &&
        !key->matches(QKeySequence::Find))
      return false;
    if (w && w->window() == scene.host && !QApplication::activePopupWidget())
      return keyPress(static_cast<QKeyEvent *>(e));
  }
  if (object != map)
    return false;
  switch (e->type()) {
  case QEvent::Wheel: {
    auto wheel = static_cast<QWheelEvent *>(e);
    auto zone = dial.stripAt(wheel->position());
    if (zone != ZoneUI::Single) {
      wheelEvent(wheel);
      return true;
    }
    break;
  }
  case QEvent::MouseButtonPress: {
    auto mouse = static_cast<QMouseEvent *>(e);
    if (mouse->button() == Qt::LeftButton &&
        dial.stripAt(mouse->position()) != ZoneUI::Single) {
      mousePressEvent(mouse);
      return true;
    }
    break;
  }
  case QEvent::MouseMove: {
    auto mouse = static_cast<QMouseEvent *>(e);
    if (dragZone != ZoneUI::Single) {
      mouseMoveEvent(mouse);
      return true;
    }
    mapHover(mouse->position());
    break;
  }
  case QEvent::MouseButtonRelease:
    if (dragZone != ZoneUI::Single) {
      mouseReleaseEvent(static_cast<QMouseEvent *>(e));
      return true;
    }
    if (std::isfinite(ringAngle) &&
        !map->onRing(static_cast<QMouseEvent *>(e)->position())) {
      ringAngle = qQNaN();
      if (map->viewChanged)
        map->viewChanged();
    }
    break;
  case QEvent::Leave:
    if (std::isfinite(ringAngle)) {
      ringAngle = qQNaN();
      if (map->viewChanged)
        map->viewChanged();
    }
    break;
  case QEvent::ToolTip:
    if (map->onRing(static_cast<QHelpEvent *>(e)->pos())) {
      QToolTip::showText(static_cast<QHelpEvent *>(e)->globalPos(),
                         "拖动刻度环旋转海图", map);
      return true;
    }
    break;
  case QEvent::UngrabMouse:
    endPress();
    if (map->draggingTargetView())
      map->cancelGesture();
    break;
  default:
    break;
  }
  return false;
}
void Console::mousePressEvent(QMouseEvent *e) {
  start = e->position();
  moved = false;
  auto b = dial.hit(start);
  dragZone = dial.stripAt(start);
  pressed = b ? b->key : C::None;
  forwarding = !b && dragZone == ZoneUI::Single &&
               (map->onRing(start) || map->containsChart(start));
  if (forwarding) {
    QApplication::sendEvent(map, e);
    return;
  }
  if (e->button() != Qt::LeftButton) {
    endPress();
    return;
  }
  map->setFocus();
  map->cancelGesture();
  update();
}
void Console::mouseMoveEvent(QMouseEvent *e) {
  if (forwarding) {
    QApplication::sendEvent(map, e);
    return;
  }
  if ((e->buttons() & Qt::LeftButton) &&
      (e->position() - start).manhattanLength() >=
          QApplication::startDragDistance())
    moved = true;
  auto b = dial.hit(e->position());
  auto next = b ? b->key : C::None;
  if (hot != next) {
    hot = next;
    setCursor(b ? Qt::PointingHandCursor : Qt::ArrowCursor);
    update();
  }
}
void Console::mouseReleaseEvent(QMouseEvent *e) {
  if (forwarding) {
    endPress();
    QApplication::sendEvent(map, e);
    return;
  }
  auto key = pressed;
  auto b = dial.hit(e->position());
  auto zone = dragZone;
  auto dy = e->position().y() - start.y();
  bool drag = moved || (e->position() - start).manhattanLength() >=
                           QApplication::startDragDistance();
  endPress();
  if (e->button() != Qt::LeftButton)
    return;
  if (drag && zone != ZoneUI::Single && std::abs(dy) > 27 * dial.scale)
    stepMenu(zone, dy < 0 ? 1 : -1);
  else if (!drag && b && b->key == key)
    activate(key);
  update();
}
void Console::wheelEvent(QWheelEvent *e) {
  auto zone = dial.stripAt(e->position());
  auto amount =
      e->angleDelta().isNull() ? e->pixelDelta().y() : e->angleDelta().y();
  if (zone != ZoneUI::Single && amount)
    stepMenu(zone, amount < 0 ? 1 : -1);
  else if (!dial.hit(e->position()) && map->containsChart(e->position()))
    QApplication::sendEvent(map, e);
  e->accept();
}
void Console::leaveEvent(QEvent *) {
  hot = C::None;
  update();
}
bool Console::keyPress(QKeyEvent *e) {
  if (e->key() == Qt::Key_Escape) {
    if (!e->isAutoRepeat())
      escape();
    return true;
  }
  if (e->matches(QKeySequence::Find)) {
    category(C::All, true);
    return true;
  }
  QWidget *focus = QApplication::focusWidget();
  if (qobject_cast<QLineEdit *>(focus) ||
      qobject_cast<QAbstractSpinBox *>(focus) ||
      qobject_cast<QPlainTextEdit *>(focus) ||
      qobject_cast<QTextEdit *>(focus) ||
      (e->modifiers() &
       (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)))
    return false;
  switch (e->key()) {
  case Qt::Key_D:
    if (!e->isAutoRepeat())
      deck->command(C::Demo);
    break;
  case Qt::Key_K:
  case Qt::Key_J:
    if (!e->isAutoRepeat())
      deck->simulate(e->key() == Qt::Key_K ? 0 : 1);
    break;
  case Qt::Key_M:
    if (!e->isAutoRepeat())
      deck->openLog();
    break;
  case Qt::Key_1:
    setWorld(false);
    break;
  case Qt::Key_2:
    setWorld(true);
    break;
  case Qt::Key_Home:
    resetView();
    break;
  case Qt::Key_H:
    if (!e->isAutoRepeat())
      focusView(!focused());
    break;
  case Qt::Key_Right:
  case Qt::Key_Left:
    map->cancelGesture();
    map->rotateBy(e->key() == Qt::Key_Left ? -5 : 5);
    break;
  case Qt::Key_Plus:
  case Qt::Key_Equal:
  case Qt::Key_Minus:
    map->cancelGesture();
    map->zoomAt(e->key() == Qt::Key_Minus ? 1 / 1.2 : 1.2,
                map->chartFrame().center());
    break;
  case Qt::Key_Space:
    if (!e->isAutoRepeat())
      activate(C::Play);
    break;
  default:
    return false;
  }
  return true;
}
} // namespace borelis
