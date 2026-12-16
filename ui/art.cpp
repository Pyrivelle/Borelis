#include "art.h"
#include <QCache>
#include <QFontMetricsF>

namespace borelis::art {
QFont font(double size, bool bold, bool mono) {
  QFont f;
  f.setFamilies(
      mono ? QStringList{"Consolas", "Cascadia Mono"}
           : QStringList{"Inter", "Microsoft YaHei UI", "Noto Sans SC"});
  f.setPixelSize(qMax(1, qRound(size)));
  f.setWeight(bold ? QFont::Bold : QFont::Medium);
  f.setStyleStrategy(QFont::NoSubpixelAntialias);
  f.setHintingPreference(QFont::PreferNoHinting);
  return f;
}
void text(QPainter &p, QString value, QPointF at, double size, QColor color,
          bool bold, Qt::Alignment align, double maxWidth, bool mono) {
  if (value.isEmpty() || maxWidth <= 0)
    return;
  // Render the lettering as outlines. This also avoids LCD colour fringes
  // when the controls sit on a transparent layer above the OpenGL surface.
  auto f = font(size, bold, mono);
  QFontMetricsF metrics(f);
  if (metrics.horizontalAdvance(value) > maxWidth)
    value = metrics.elidedText(value, Qt::ElideRight, maxWidth);
  static QCache<QString, QPainterPath> cache(384);
  auto key = QString::number(f.pixelSize() * 4 + 2 * bold + mono) + "/" + value;
  auto path = cache.object(key);
  if (!path) {
    path = new QPainterPath;
    path->addText(0, 0, f, value);
    cache.insert(key, path);
  }
  const QRectF box = path->boundingRect();
  const double anchor = align.testFlag(Qt::AlignRight)  ? box.right()
                        : align.testFlag(Qt::AlignLeft) ? box.left()
                                                        : box.center().x();
  p.save();
  p.translate(at - QPointF(anchor, box.center().y()));
  p.fillPath(*path, color);
  p.restore();
}
void wordmark(QPainter &p, QPointF center, double size) {
  p.save();
  QFont f("Arial Black");
  f.setPixelSize(qRound(size));
  f.setWeight(QFont::Black);
  f.setItalic(true);
  f.setLetterSpacing(QFont::AbsoluteSpacing, -.7);
  QPainterPath shape;
  shape.addText(0, 0, f, "BORELIS");
  auto bounds = shape.boundingRect();
  p.translate(center);
  p.scale(size * 4.25 / bounds.width(), size * .77 / bounds.height());
  p.translate(-bounds.center());
  p.fillPath(shape, QColor("#f1f2ee"));
  p.restore();
}
void chevron(QPainter &p, QPointF center, double angle, QColor color,
             double size) {
  p.save();
  p.translate(center);
  p.rotate(angle);
  p.setPen(QPen(color, 2.1));
  p.drawPolyline(
      QPolygonF{{-size, -size * .5}, {0, size * .5}, {size, -size * .5}});
  p.restore();
}
void diamond(QPainter &p, QPointF center, QColor color, double size) {
  p.save();
  p.translate(center);
  p.setPen(Qt::NoPen);
  p.setBrush(color);
  p.drawPolygon(QPolygonF{{0, -size}, {size, 0}, {0, size}, {-size, 0}});
  p.restore();
}
void line(QPainter &p, QPointF a, QPointF b, QBrush color, double width) {
  p.setPen(QPen(color, width, Qt::SolidLine, Qt::FlatCap));
  p.drawLine(a, b);
}
QLinearGradient fade(QPointF start, QPointF end,
                     std::initializer_list<QColor> colors) {
  QLinearGradient g(start, end);
  int i = 0;
  for (auto color : colors)
    g.setColorAt(double(i++) / (colors.size() - 1), color);
  return g;
}
QPainterPath cut(QRectF box, double slope) {
  QPainterPath path;
  path.addPolygon(QPolygonF{box.topLeft() + QPointF(slope, 0), box.topRight(),
                            box.bottomRight() - QPointF(slope, 0),
                            box.bottomLeft()});
  path.closeSubpath();
  return path;
}
QPainterPath face(QRectF b, double tilt) {
  double dx = std::clamp(tilt, -1.5, 1.5) * b.height() * .089;
  double L = b.left() - dx, B = b.left() + dx, U = b.right() - dx,
         V = b.right() + dx;
  double top = b.top(), bottom = b.bottom();
  QPainterPath path;
  path.addPolygon(QPolygonF{{L + 7, top},
                            {U - 5, top},
                            {U, top + 5},
                            {V - 1, bottom - 7},
                            {V - 8, bottom},
                            {B + 5, bottom},
                            {B, bottom - 5},
                            {L, top + 7}});
  path.closeSubpath();
  return path;
}
void fill(QPainter &p, const QPainterPath &path, QBrush brush, QColor edge,
          double width) {
  p.fillPath(path, brush);
  if (edge.alpha())
    p.strokePath(path, QPen(edge, width));
}
void drawFace(QPainter &p, const QPainterPath &path, QRectF b, bool active,
              bool hovered) {
  p.save();
  p.strokePath(path, QPen(QColor(active || hovered ? "#fae573" : "#98a09f"), 7,
                          Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.strokePath(path, QPen(QColor("#1d2426"), 4, Qt::SolidLine, Qt::RoundCap,
                          Qt::RoundJoin));
  auto gradient = fade(
      b.topLeft(), b.bottomRight(),
      active ? std::initializer_list<QColor>{"#dfbd20", "#ffe875", "#ffdc38"}
      : hovered
          ? std::initializer_list<QColor>{"#fff7d6", "#fffef8", "#fff9d2"}
          : std::initializer_list<QColor>{"#b8c0bf", "#eef0ed", "#d5d9d5"});
  p.fillPath(path, gradient);
  p.setClipPath(path, Qt::IntersectClip);
  for (double j = b.left() - b.height(); j < b.right() + b.height(); j += 5)
    line(p, {j + b.height() * .72, b.top()}, {j, b.bottom()},
         QColor(36, 63, 62, 12), 1.2);
  p.translate(b.center());
  p.scale(1 - 9 / b.width(), 1 - 8 / b.height());
  p.translate(-b.center());
  p.strokePath(path, QPen(QColor(115, 127, 128, 46), 1.5));
  p.restore();
}
} // namespace borelis::art
