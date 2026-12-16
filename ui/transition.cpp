#include "transition.h"
#include <QCoreApplication>
namespace borelis {
Transitions::Tween::Tween() {
  setStartValue(0.);
  setEndValue(1.);
  QEasingCurve smooth;
  smooth.setCustomType([](qreal t) { return t * t * (3 - 2 * t); });
  setEasingCurve(smooth);
  connect(this, &QVariantAnimation::valueChanged, this,
          [this](const QVariant &v) {
            if (apply)
              apply(v.toDouble());
          });
}
void Transitions::Tween::begin(bool enabled, int duration,
                               std::function<void(double)> fn) {
  stop();
  apply = {};
  setCurrentTime(0);
  setDuration(duration);
  apply = std::move(fn);
  if (enabled)
    start();
  else
    apply(1);
}
void Transitions::Tween::end() {
  if (state() == Running)
    setCurrentTime(duration());
}
Transitions::Transitions(QObject *p, std::function<void()> fn)
    : QObject(p), changed(std::move(fn)) {
  enabled = !QCoreApplication::arguments().contains("--no-animations");
}
bool Transitions::busy() const {
  for (auto a : {&panel, &focus, &left, &right})
    if (a->state() == QAbstractAnimation::Running)
      return true;
  return false;
}
void Transitions::setAnimations(bool animate) {
  enabled = animate;
  if (!animate)
    for (auto a : {&panel, &focus, &left, &right})
      a->end();
}
void Transitions::setFocusView(bool active) {
  if (focused() == active)
    return;
  focusTarget[state.world] = active;
  focus.begin(enabled, 355, [this, from = state.focus, active](double p) {
    state.focus = from * (1 - p) + int(active) * p;
    changed();
  });
}
void Transitions::expand(int index) {
  if (target == index)
    return;
  target = index;
  if (index >= 0)
    state.active = index;
  panel.begin(enabled, index < 0 ? 255 : 315,
              [this, index, from = state.open, gaps = state.gaps](double p) {
                state.open = from * (1 - p) + int(index >= 0) * p;
                for (int i = 0; i < int(gaps.size()); ++i)
                  state.gaps[i] = gaps[i] * (1 - p) + int(i == index) * p;
                if (index < 0 && p == 1.)
                  state.active = -1;
                changed();
              });
}
void Transitions::resetMenus() {
  panel.stop();
  left.stop();
  right.stop();
  target = state.active = -1;
  state.leftRow = state.rightRow = 0;
  state.leftScroll = state.rightScroll = state.open = 0;
  state.gaps = {};
}
void Transitions::scroll(ZoneUI zone, int offset) {
  bool lhs = zone == ZoneUI::Left;
  int &goal = lhs ? state.leftRow : state.rightRow;
  int limit = state.rows(zone);
  offset = std::clamp(offset, 0, limit);
  if (goal == offset)
    return;
  goal = offset;
  auto from = lhs ? state.leftScroll : state.rightScroll;
  (lhs ? left : right).begin(enabled, 220, [this, lhs, from, offset](double p) {
    (lhs ? state.leftScroll : state.rightScroll) = from * (1 - p) + offset * p;
    changed();
  });
}
void Transitions::projection(bool world) {
  if (state.world == world)
    return;
  focus.stop();
  state.world = world;
  state.focus = focused() ? 1 : 0;
  state.leftPane = state.rightPane = false;
  changed();
}
} // namespace borelis
