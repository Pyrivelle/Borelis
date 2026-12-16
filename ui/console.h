#pragma once
#include "situation.h"
#include "targetlist.h"
#include "transition.h"
namespace borelis {
class Decoration;
class ShipDeck;
// Full-size sibling of the GL surface. Only the rendered controls participate
// in mouse input. The clipping frame and decorative artwork never take focus.
class Console final : public QWidget {
public:
  Console(QWidget *host, Situation &, QMenu *dataMenu);
  ~Console() override;
  void setWorld(bool);
  void resetView();
  void focusView(bool);
  void setStatus(QString text);
  void setIceStatus(QString text, QString detail);
  void setAnimations(bool);
  bool busy() const;
  ShipDeck *deck = nullptr;
  bool focused() const { return transitions.focused(); }
  const Dial &geometryModel() const { return dial; }
  void activate(Command);
  std::function<void()> showLatest;
  TargetList *targets;

protected:
  void paintEvent(QPaintEvent *) override;
  void resizeEvent(QResizeEvent *) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void wheelEvent(QWheelEvent *) override;
  void leaveEvent(QEvent *) override;
  bool event(QEvent *) override;
  bool eventFilter(QObject *, QEvent *) override;

private:
  friend class Decoration;
  friend class ShipDeck;
  Situation &scene;
  SituationMap *map;
  Decoration *decoration;
  QWidget *drawer;
  QMenu *dataMenu, *toolMenu;
  QAction *animationAction;
  Transitions transitions;
  Dial dial;
  Command hot = Command::None, pressed = Command::None, group = Command::All;
  ZoneUI dragZone = ZoneUI::Single;
  QPointF start;
  bool moved = false, searchPending = false, forwarding = false;
  bool lastShowTargets = true;
  double ringAngle = qQNaN();
  QString coord, statusText, iceText, iceTip, prompt;
  void relayout();
  void refreshPrompt();
  void stepMenu(ZoneUI, int);
  void category(Command key, bool search = false);
  void showList(QString);
  void showInspector();
  void reveal(Command);
  void closeDrawer();
  void escape();
  void mapHover(QPointF pos);
  void drawCategory(QPainter &, const ButtonShape &) const;
  void drawTool(QPainter &, const ButtonShape &) const;
  void drawSingle(QPainter &, const ButtonShape &) const;
  QString tooltip(Command) const;
  bool keyPress(QKeyEvent *);
  void endPress();
  void triggerTool(Tool);
  void setPane(bool left, bool right);
  bool isActive(Command) const;
};
} // namespace borelis
