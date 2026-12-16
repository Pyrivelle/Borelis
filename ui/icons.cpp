#include "art.h"

namespace borelis::art {
// All pictograms share the 24-unit grid, round caps and joins of the mockup.
// Geometry remains vector data at every scale, including fractional DPR.
void icon(QPainter &p, Glyph g, QPointF center, double extent, QColor color) {
  p.save();
  p.translate(center);
  p.scale(extent / 24, extent / 24);
  p.translate(-12, -12);
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(color, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  auto stroke = [&](QPolygonF v) { p.drawPolyline(v); };
  auto circle = [&](int x, int y, double r) {
    p.drawEllipse(QPointF(x, y), r, r);
  };
  auto dot = [&](int x, int y, double r) {
    p.save();
    p.setBrush(color);
    circle(x, y, r);
    p.restore();
  };
  auto solid = [&](QPolygonF v) {
    p.save();
    p.setBrush(color);
    p.drawPolygon(v);
    p.restore();
  };
  QPainterPath a;
  switch (g) {
  case Glyph::Mail:
    p.drawRect(2, 5, 20, 14);
    stroke({{2, 5}, {12, 13}, {22, 5}});
    p.drawLine(2, 19, 9, 12);
    p.drawLine(22, 19, 15, 12);
    break;
  case Glyph::Plan:
    p.drawRect(4, 3, 16, 18);
    stroke({{7, 8}, {9, 10}, {12, 6}});
    stroke({{7, 15}, {9, 17}, {12, 13}});
    p.drawLine(14, 8, 17, 8);
    p.drawLine(14, 15, 17, 15);
    break;
  case Glyph::Write:
    p.drawPolygon(QPolygonF{{4, 17}, {17, 4}, {20, 7}, {7, 20}, {3, 21}});
    p.drawLine(14, 7, 17, 10);
    p.drawLine(13, 20, 21, 20);
    break;
  case Glyph::Sos:
    a.moveTo(6, 17);
    a.lineTo(6, 11);
    a.arcTo(6, 5, 12, 12, 180, -180);
    a.lineTo(18, 17);
    p.drawPath(a);
    p.drawRect(3, 18, 18, 3);
    p.drawLine(12, 1, 12, 3);
    p.drawLine(2, 5, 4, 7);
    p.drawLine(22, 5, 20, 7);
    p.drawArc(9, 9, 6, 6, 90 * 16, 90 * 16);
    break;
  case Glyph::Radio:
    for (int d : {6, 11})
      for (int angle : {-47, 133})
        p.drawArc(12 - d, 12 - d, 2 * d, 2 * d, angle * 16, 94 * 16);
    dot(12, 12, 1.8);
    break;
  case Glyph::Tick:
    stroke({{4, 12}, {9, 17}, {21, 5}});
    break;
  case Glyph::List:
    circle(10, 10, 7);
    p.drawLine(15, 15, 22, 22);
    p.drawLine(7, 10, 13, 10);
    p.drawLine(10, 7, 10, 13);
    break;
  case Glyph::Alarm:
    stroke({{12, 3}, {22, 21}, {2, 21}, {12, 3}});
    p.drawLine(12, 9, 12, 14);
    p.drawPoint(12, 17);
    break;
  case Glyph::Boat:
    stroke({{4, 18}, {2, 12}, {12, 8}, {22, 12}, {20, 18}});
    stroke({{6, 10}, {6, 5}, {18, 5}, {18, 10}});
    p.drawLine(12, 1, 12, 5);
    p.drawLine(12, 9, 12, 18);
    a.moveTo(2, 21);
    a.quadTo(4, 22, 7, 20);
    a.quadTo(12, 23, 17, 20);
    a.quadTo(20, 22, 22, 21);
    break;
  case Glyph::Rescue:
    circle(12, 12, 9.8);
    circle(12, 12, 4);
    p.setPen(QPen(color, 4, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(6, 6, 8, 8);
    p.drawLine(16, 16, 18, 18);
    p.drawLine(6, 18, 8, 16);
    p.drawLine(16, 8, 18, 6);
    break;
  case Glyph::Station:
    p.drawLine(9, 21, 15, 21);
    p.drawLine(12, 14, 12, 21);
    dot(12, 10, 2);
    a.moveTo(5, 4);
    a.quadTo(-1, 10, 5, 16);
    a.moveTo(19, 4);
    a.quadTo(25, 10, 19, 16);
    a.moveTo(8, 7);
    a.quadTo(5, 10, 8, 13);
    a.moveTo(16, 7);
    a.quadTo(19, 10, 16, 13);
    break;
  case Glyph::Plane:
    a.moveTo(10, 9);
    a.lineTo(10, 4);
    a.quadTo(12, -1, 14, 4);
    for (auto v : QPolygonF{{14, 9},
                            {22, 14},
                            {22, 16},
                            {14, 14},
                            {14, 19},
                            {17, 21},
                            {17, 22},
                            {12, 21},
                            {7, 22},
                            {7, 21},
                            {10, 19},
                            {10, 14},
                            {2, 16},
                            {2, 14}})
      a.lineTo(v);
    a.closeSubpath();
    break;
  case Glyph::Reset:
    a.arcMoveTo(3.75, 3.6, 16, 16, 169);
    a.arcTo(3.75, 3.6, 16, 16, 169, -305);
    stroke({{4, 4}, {4, 10}, {10, 10}});
    circle(12, 12, 2);
    break;
  case Glyph::Ice:
    for (int i = 0; i < 6; i++) {
      p.drawLine(12, 1, 12, 12);
      stroke({{8.5, 3.5}, {12, 7}, {15.5, 3.5}});
      p.translate(12, 12);
      p.rotate(60);
      p.translate(-12, -12);
    }
    break;
  case Glyph::Ruler:
    p.drawPolygon(QPolygonF{{2, 16}, {16, 2}, {22, 8}, {8, 22}});
    p.drawLine(6, 12, 9, 15);
    p.drawLine(QPointF(9.5, 8.5), QPointF(11.5, 10.5));
    p.drawLine(13, 5, 16, 8);
    break;
  case Glyph::Layers:
    p.drawPolygon(QPolygonF{{12, 2}, {22, 7}, {12, 12}, {2, 7}});
    stroke({{2, 12}, {12, 17}, {22, 12}});
    stroke({{2, 17}, {12, 22}, {22, 17}});
    break;
  case Glyph::Grid:
    circle(12, 12, 10);
    p.drawLine(2, 12, 22, 12);
    a.moveTo(5, 5);
    a.quadTo(12, 9, 19, 5);
    a.moveTo(5, 19);
    a.quadTo(12, 15, 19, 19);
    a.moveTo(12, 2);
    a.quadTo(2, 12, 12, 22);
    a.quadTo(22, 12, 12, 2);
    break;
  case Glyph::Names:
    stroke({{3, 18}, {9, 3}, {15, 18}});
    p.drawLine(5, 13, 13, 13);
    p.drawLine(21, 19, 21, 11);
    p.drawEllipse(QRectF(13.4, 10.5, 7.6, 8));
    break;
  case Glyph::Symbol:
    solid({{12, 2}, {20, 21}, {12, 16}, {4, 21}});
    break;
  case Glyph::Clear:
    p.drawLine(5, 6, 19, 6);
    p.drawLine(9, 3, 15, 3);
    stroke({{7, 6}, {8, 21}, {16, 21}, {17, 6}});
    p.drawLine(10, 11, 14, 17);
    p.drawLine(14, 11, 10, 17);
    break;
  case Glyph::Cross:
  case Glyph::Locate:
    circle(12, 12, 8);
    p.drawLine(12, 1, 12, 6);
    p.drawLine(12, 18, 12, 23);
    p.drawLine(1, 12, 6, 12);
    p.drawLine(18, 12, 23, 12);
    dot(12, 12, 1);
    break;
  case Glyph::Polar:
    circle(12, 12, 9);
    circle(12, 12, 4);
    p.drawLine(12, 1, 12, 23);
    p.drawLine(1, 12, 23, 12);
    p.drawLine(5, 5, 19, 19);
    p.drawLine(5, 19, 19, 5);
    break;
  case Glyph::Globe:
    p.drawRect(QRectF(2, 5, 20, 14));
    p.drawLine(2, 12, 22, 12);
    a.moveTo(9, 5);
    a.quadTo(5, 12, 9, 19);
    a.moveTo(15, 5);
    a.quadTo(19, 12, 15, 19);
    break;
  case Glyph::Back:
  case Glyph::Arrow:
    if (g == Glyph::Back) {
      p.translate(24, 0);
      p.scale(-1, 1);
    }
    p.drawLine(4, 12, 20, 12);
    stroke({{14, 6}, {20, 12}, {14, 18}});
    break;
  case Glyph::Pause:
    p.setBrush(color);
    p.drawRect(7, 5, 3, 14);
    p.drawRect(14, 5, 3, 14);
    break;
  case Glyph::Play:
    solid({{6, 4}, {19, 12}, {6, 20}});
    break;
  case Glyph::Close:
    p.drawLine(5, 5, 19, 19);
    p.drawLine(5, 19, 19, 5);
    break;
  case Glyph::Route:
    circle(4, 17, 2);
    circle(20, 7, 2);
    circle(10, 6, 2);
    circle(14, 18, 2);
    p.drawLine(5, 15, 9, 8);
    p.drawLine(11, 8, 13, 16);
    p.drawLine(15, 16, 19, 9);
    break;
  case Glyph::Area:
    p.drawRect(5, 5, 14, 14);
    p.setBrush(color);
    for (int x : {5, 19})
      for (int y : {5, 19})
        p.drawRect(x - 1, y - 1, 2, 2);
    break;
  case Glyph::Clock:
    circle(12, 12, 9);
    stroke({{12, 6}, {12, 12}, {17, 15}});
    break;
  case Glyph::Data:
    p.drawEllipse(QRectF(3, 2.5, 18, 6));
    for (int y : {10, 17})
      p.drawArc(QRectF(3, y - 2, 18, 6), 180 * 16, 180 * 16);
    p.drawLine(3, 6, 3, 18);
    p.drawLine(21, 6, 21, 18);
    break;
  case Glyph::Options:
    for (int i = 0; i < 3; i++) {
      int y = 5 + 7 * i, x = i == 1 ? 15 : 8;
      p.drawLine(2, y, x - 2, y);
      p.drawLine(x + 2, y, 22, y);
      circle(x, y, 2);
    }
    break;
  case Glyph::Import:
    stroke({{3, 14}, {3, 21}, {21, 21}, {21, 14}});
    p.drawLine(12, 2, 12, 15);
    stroke({{7, 10}, {12, 15}, {17, 10}});
    break;
  case Glyph::Roster:
    circle(9, 8, 4);
    a.moveTo(2, 20);
    a.cubicTo(2, 12, 16, 12, 16, 20);
    stroke({{15, 9}, {18, 12}, {23, 6}});
    break;
  }
  if (!a.isEmpty())
    p.drawPath(a);
  p.restore();
}
} // namespace borelis::art
