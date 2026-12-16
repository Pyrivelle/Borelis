#pragma once
#include "model.h"
#include "widget.h"
namespace borelis {
enum class Gesture { Click, DoubleClick, Menu };
enum class Tool { Explore, Measure, Route, Box, Ice, Coordinates };
struct MapPick {
  Gesture gesture;
  QString id;
  std::optional<QPointF> ll;
  QPointF pixel;
};
struct Marker {
  QString id;
  QPointF anchor, pixel;
  QRectF label;
  QString caption;
  int priority;
};
struct IceGuides {
  QPointF origin;
  Nearest ice, pack;
};
class SituationMap final : public BorelisMapWidget {
public:
  explicit SituationMap(QWidget *parent = nullptr);
  TargetManager *manager = nullptr;
  Viewer viewer;
  QString selected, following;
  // Transient ship-side overlay. The inbound target states remain
  // authoritative.
  QHash<QString, QString> exerciseAlerts;
  QString shipLink;
  bool assisting = false;
  bool distressed(const Target &t) const {
    return t.distress() || exerciseAlerts.contains(t.id);
  }
  QSet<QString> trails, scenario, highlighted;
  std::optional<QPointF> probe;
  std::optional<IceGuides> guides;
  bool showGuides = false;
  QList<RoutePart> routeParts;
  static QColor routeColor(Zone);
  Tool tool = Tool::Explore;
  QList<QPointF> points;
  QString prompt;
  bool historicalIce = false;
  QString iceSummary() const;
  std::function<void()> promptChanged;
  QString message() const { return notice.isEmpty() ? prompt : notice; }
  void dismissNotice();
  void cancelGesture();
  void setAnimations(bool enabled);
  bool draggingTargetView() const { return down; }
  bool showTargets = true, editingTool = false;
  std::function<void(MapPick)> pick;
  std::function<void()> freePan;
  std::function<void()> escape;
  std::function<void()> finish;
  QList<Marker> markers() const;
  QString hit(QPointF pos) const;
  QString hoveredId() const { return hovering ? pointed : QString(); }
  double symbolAngle(const Target &) const;
  void clearHover();
  void changed(bool newAlert = false);
  void notify(QString message);
  static QColor color(const Target &, bool own);
  static void icon(QPainter &, const Target &, bool own, double angle);
  QColor displayColor(const Target &t) const {
    return exerciseAlerts.contains(t.id) ? QColor("#ff6351")
                                         : color(t, t.id == viewer.ownShip);
  }

protected:
  void paintSymbols(QPainter &) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void mouseDoubleClickEvent(QMouseEvent *) override;
  void wheelEvent(QWheelEvent *) override;
  void leaveEvent(QEvent *) override;
  void keyPressEvent(QKeyEvent *) override;

private:
  QTimer hoverDelay, alarmTimer, noticeTimer, clickDelay;
  std::optional<MapPick> pending;
  QElapsedTimer toolClick;
  QSet<QString> alarms;
  QString notice;
  QElapsedTimer pulse;
  struct Layout {
    const TargetManager *source = nullptr;
    quint64 revision = 0;
    QSize size;
    QRectF frame;
    Camera camera;
    bool world = false, names = true;
    QString selected, ownShip, link;
    QSet<QString> highlighted, scenario;
    QList<Marker> symbols;
  };
  mutable Layout layoutCache;
  QPointF pressed, cursorPos;
  bool down = false, moved = false, ignoreRelease = false, hovering = false;
  bool animations = true;
  QString pointed;
  QPointF toolPixel;
  std::optional<QPointF> hoverPosition;
  void hover();
  void dispatch(Gesture, QPointF);
  void drawPath(QPainter &, const QList<QPointF> &, QColor,
                bool geodesic) const;
  void drawTools(QPainter &) const;
  void drawAssociation(QPainter &) const;
  static void drawIcon(QPainter &, const Target &, QColor, double);
  void drawGuides(QPainter &, const QList<Marker> &) const;
  void drawHover(QPainter &) const;
};
} // namespace borelis
