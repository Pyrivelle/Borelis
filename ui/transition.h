#pragma once
#include "dial.h"
#include <QVariantAnimation>

namespace borelis {
// One timeline per independent gesture. Retargeting uses the current displayed
// value, including the accordion gaps, never an old completion callback.
class Transitions : public QObject {
public:
  explicit Transitions(QObject *parent, std::function<void()> relayout);
  DialState state;
  void setAnimations(bool);
  bool animations() const { return enabled; }
  bool busy() const;
  void setFocusView(bool active);
  void expand(int index);
  void resetMenus();
  void scroll(ZoneUI zone, int offset);
  void projection(bool world);
  bool focused() const { return focusTarget[state.world]; }
  int expanded() const { return target; }

private:
  class Tween : public QVariantAnimation {
  public:
    Tween();
    std::function<void(double)> apply;
    void begin(bool enabled, int duration, std::function<void(double)>);
    void end();
  };
  std::function<void()> changed;
  Tween panel, focus, left, right;
  int target = -1;
  bool focusTarget[2] = {false, false};
  bool enabled = true;
};
} // namespace borelis
