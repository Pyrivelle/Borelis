#pragma once
#include <QPainter>
#include <QPainterPath>

namespace borelis::art {
inline const QColor gold("#ffdb32"), red("#ff6351"), ink("#14191b"),
    white("#edf0ed"), grey("#acb8ba");
enum class Glyph {
  List,
  Alarm,
  Rescue,
  Station,
  Boat,
  Plane,
  Roster,
  Reset,
  Ice,
  Ruler,
  Layers,
  Grid,
  Names,
  Symbol,
  Cross,
  Clear,
  Globe,
  Polar,
  Arrow,
  Back,
  Locate,
  Pause,
  Play,
  Close,
  Route,
  Area,
  Clock,
  Data,
  Options,
  Import,
  Mail,
  Plan,
  Write,
  Sos,
  Radio,
  Tick
};
QFont font(double size, bool bold = false, bool mono = false);
void text(QPainter &, QString value, QPointF at, double size,
          QColor color = white, bool bold = false,
          Qt::Alignment align = Qt::AlignHCenter, double maxWidth = 1000,
          bool mono = false);
void wordmark(QPainter &, QPointF center, double size);
void icon(QPainter &, Glyph, QPointF center, double extent, QColor color);
void chevron(QPainter &, QPointF center, double angle, QColor color,
             double size);
void diamond(QPainter &, QPointF center, QColor color, double size);
void line(QPainter &, QPointF a, QPointF b, QBrush color, double width = 1);
QLinearGradient fade(QPointF start, QPointF end,
                     std::initializer_list<QColor> colors);
QPainterPath cut(QRectF box, double slope);
QPainterPath face(QRectF box, double tilt);
void drawFace(QPainter &, const QPainterPath &, QRectF box, bool active,
              bool hovered);
void fill(QPainter &, const QPainterPath &, QBrush brush,
          QColor edge = Qt::transparent, double width = 1);
} // namespace borelis::art
