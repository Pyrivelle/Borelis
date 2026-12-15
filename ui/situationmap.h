#pragma once
#include "model.h"
#include "widget.h"
namespace borelis {
enum class Gesture { Click, DoubleClick, Menu };
enum class Tool { Explore, Measure, Route, Box };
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
  QSet<QString> trails, scenario, highlighted;
  std::optional<QPointF> probe;
  std::optional<IceGuides> guides;
  bool showGuides = false;
  QList<RoutePart> routeParts;
  static QColor routeColor(Zone);
  Tool tool = Tool::Explore;
  QList<QPointF> points;
  QString prompt;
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
  void changed();
  void notify(QString message);
  static QColor color(const Target &, bool own);
  static void icon(QPainter &, const Target &, bool own, double angle);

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
  QTimer hoverDelay, alarmTimer, noticeTimer;
  QString notice;
  QElapsedTimer pulse;
  struct Layout {
    const TargetManager *source = nullptr;
    quint64 revision = 0;
    QSize size;
    Camera camera;
    bool world = false;
    QString selected, ownShip;
    QSet<QString> highlighted, scenario;
    QList<Marker> symbols;
  };
  mutable Layout layoutCache;
  QPointF pressed, cursorPos;
  bool down = false, moved = false, ignoreRelease = false, hovering = false;
  QString pointed, lastClicked;
  std::optional<QPointF> hoverPosition;
  void hover();
  void dispatch(Gesture, QPointF);
  void drawPath(QPainter &, const QList<QPointF> &, QColor,
                bool geodesic) const;
  void drawTools(QPainter &) const;
  void drawGuides(QPainter &, const QList<Marker> &) const;
  void drawHover(QPainter &) const;
};
} // namespace borelis
