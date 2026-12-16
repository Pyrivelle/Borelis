#pragma once
#include "dial.h"
#include "exercise.h"
#include <QVariantAnimation>
#include <QWidget>

namespace borelis {
class Console;
class Situation;
class SituationMap;
enum class SheetPage {
  Closed,
  Profile,
  Risk,
  Checklist,
  Job,
  Decline,
  Demo,
  Log,
  Packet,
  Network,
  Progress,
  Supplement,
  End,
  Reset
};

// Native sibling of Console. Hit paths are transformed by exactly the same
// painter transforms as the visible controls, including world and HiDPI views.
class ShipDeck final : public QWidget {
public:
  ShipDeck(QWidget *host, Console &, Situation &);
  ship::Exercise exercise;
  void arrange();
  void sync();
  void sample(bool on);
  void simulate(int seed);
  bool command(Command);
  bool back();
  void closeSide(bool left);
  void openLog();
  void endAnimations();
  bool busy() const;
  QPointF point(const QString &key) const;
  SheetPage leftPage() const { return lhs.page; }
  SheetPage rightPage() const { return rhs.page; }

protected:
  void paintEvent(QPaintEvent *) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void mouseMoveEvent(QMouseEvent *) override;
  void leaveEvent(QEvent *) override;
  void wheelEvent(QWheelEvent *) override;
  bool event(QEvent *) override;

private:
  struct Slide {
    QVariantAnimation tween;
    double value = 0;
    bool goal = false;
  };
  struct Side : Slide {
    SheetPage page = SheetPage::Closed, displayed = SheetPage::Closed;
  };
  struct Hit {
    QString key;
    QPainterPath path;
    QString hint;
  };
  friend struct Sheet;
  Console &desk;
  Situation &scene;
  SituationMap *map;
  Side lhs, rhs;
  Slide notice;
  SheetPage packetBack = SheetPage::Log;
  ship::MessageId packet = 0;
  QString card, displayedCard, reading;
  int reason = -1, firstRow = 0, packetOffset = 0, packetLines = 0;
  QStringList selectedCauses, selectedNeeds;
  QRectF riskBox, sosBox, shipBox, commBox, noticeBox, leftBox, rightBox;
  bool compact = false, live = true;
  QList<Hit> hits;
  QPointF down;
  QString hot, pressed;
  void slide(Slide &, bool show);
  void open(Side &, SheetPage);
  void setPage(Side &, SheetPage);
  void refresh();
  void marks();
  void raiseAlarm();
  void showJob(QString id);
  void fitPair(const ship::Request &);
  void decide(bool yes);
  void edit();
  void showPacket(ship::MessageId, SheetPage from);
  void moveLog(int amount);
  void act(const QString &);
  const Hit *at(QPointF pos) const;
  bool hit(QPainter &, const QString &, const QPainterPath &,
           QString hint = {});
  bool hit(QPainter &, const QString &, QRectF, QString hint = {});
  QString ownStatus() const;
  void drawHeader(QPainter &);
  void drawCompact(QPainter &);
  void drawNotice(QPainter &);
  void drawSheet(QPainter &, bool left);
  void drawLeft(Sheet &);
  void drawRight(Sheet &);
  void drawHistory(Sheet &);
  void drawReport(Sheet &);
};
namespace shipart {
inline const QColor amber("#ffbb52"), teal("#59e1c7"), flame("#ff6959"),
    blue("#84d9f9");
QPainterPath slab(QRectF);
QString roman(int level);
void vessel(QPainter &, QPointF, double);
} // namespace shipart
} // namespace borelis
