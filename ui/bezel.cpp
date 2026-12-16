#include "dial.h"
#include <QVector3D>
#include <cmath>

namespace borelis {
using namespace art;
namespace {
QColor rgba(quint32 value) {
  return QColor::fromRgba((value >> 8) | (value << 24));
}
void plus(QPainter &p, QPointF pt, double n, QColor c) {
  line(p, pt - QPointF(n, 0), pt + QPointF(n, 0), c, 1.2);
  line(p, pt - QPointF(0, n), pt + QPointF(0, n), c, 1.2);
}
void dot(QPainter &p, QPointF pt, double r, QColor edge, double width = 1,
         QColor color = Qt::transparent) {
  p.setPen(QPen(edge, width));
  p.setBrush(color);
  p.drawEllipse(pt, r, r);
}
void arc(QPainter &p, QPointF origin, double r, double start, double end,
         QBrush color, double width = 1) {
  p.setPen(QPen(color, width, Qt::SolidLine, Qt::FlatCap));
  p.setBrush(Qt::NoBrush);
  p.drawArc(QRectF(origin - QPointF(r, r), QSizeF(2 * r, 2 * r)),
            qRound(-start * 16), qRound((start - end) * 16));
}
struct Arc {
  double r, a, b;
  quint32 c;
  double width;
};
constexpr Arc ornaments[] = {
    {497, -73, 73, 0x11151772, 78},  {545, -60, 53, 0x75808238, 1.5},
    {738, -71, 59, 0x7c898650, 1.6}, {752, -32, -19, 0xb0bab773, 3},
    {752, -16, 7, 0x89939140, 13},   {752, 8, 16, 0x9faaa754, 6},
    {752, 21, 53, 0x8c999754, 1.6},  {811, -62, 40, 0xc6d4d32b, 1},
    {698, 28, 42, 0x75858952, 2},    {688, -60, -32, 0x8b99995e, 1.6},
    {610, 31, 76, 0x626b6f47, 1}};
constexpr Arc bright[2][4] = {
    {{738, 18, 29}, {752, -24, -10}, {688, -44, -33}, {610, 38, 48}},
    {{738, -34, -22}, {689, -44, -38}, {610, 29, 42}, {752, 5, 13}}};
constexpr Arc segments[] = {
    {35, -65, -44, 0xd6d9d5ff, 5},     {35, -42, -27, 0xf2f2e9ff, 7},
    {35, -25, -19, 0x9fa9a6ff, 6},     {35, -14, 8, 0xd7dedbff, 7},
    {35, 10, 26, 0x949f9cff, 6},       {35, 28, 42, 0xc6cbc5ff, 6},
    {35, 44, 52, 0xebebe0ff, 5},       {35, 54, 74, 0x6b7772ff, 4},
    {35, 106, 129, 0xb6bbb4ff, 5},     {35, 132, 143, 0xe9ede6ff, 6},
    {35, 146, 169, 0xa2adaaff, 6},     {35, 171, 188, 0xebeee9ff, 7},
    {35, 190, 194, 0x737d7cff, 6},     {35, 196, 213, 0xc2c8c1ff, 6},
    {35, 215, 235, 0xe7e9e3ff, 6},     {35, 238, 252, 0x9ba4a0ff, 4},
    {50, -146, -34, 0xd4b341be, 1.25}, {50, -18, 33, 0xd4b341be, 1.25},
    {50, 39, 66, 0xd4b341be, 1.25},    {50, 116, 137, 0xd4b341be, 1.25},
    {50, 142, 204, 0xd4b341be, 1.25}};
void logo(QPainter &p, QPointF center) {
  p.save();
  p.translate(center);
  p.setPen(Qt::NoPen);
  p.setBrush(rgba(0x0b0f10f5));
  p.drawPolygon(QPolygonF{{-136, -27},
                          {-101, -11},
                          {-83, -20},
                          {82, -20},
                          {98, -12},
                          {136, -27},
                          {94, 8},
                          {75, 17},
                          {-75, 17},
                          {-94, 8}});
  p.save();
  p.translate(-96, -17);
  p.scale(.92, .92);
  p.setBrush(gold);
  p.drawPolygon(QPolygonF{
      {19, 1}, {2, 34}, {15, 28}, {20, 15}, {25, 27}, {38, 34}, {21, 1}});
  p.drawPolygon(QPolygonF{{19, 24}, {15, 34}, {20, 38}, {25, 34}, {21, 24}});
  p.restore();
  wordmark(p, {14, 0}, 32);
  for (double d : {-1., 1.}) {
    line(p, {d * 94, 6}, {d * 126, -9}, QColor("#d5bc3a"), 1.5);
    line(p, {d * 97, 9}, {d * 117, 0}, rgba(0xd5bc3a85));
  }
  p.restore();
}
} // namespace

void Dial::paintBackdrop(QPainter &p, bool highlights) const {
  const QPointF center(x, y);
  auto halo = [&](QPointF pt, double radius, QColor c) {
    QRadialGradient g(pt, radius);
    g.setColorAt(0, c);
    c.setAlpha(0);
    g.setColorAt(1, c);
    p.fillRect(centered(pt.x(), pt.y(), radius * 2, radius * 2), g);
  };
  if (!highlights) {
    double radius = std::max(w * .56, h * .72);
    QRadialGradient g(center, radius);
    g.setColorAt(50 / radius, QColor("#394043"));
    g.setColorAt(.46 + 27 / radius, QColor("#242a2c"));
    g.setColorAt(.83 + 8.5 / radius, QColor("#0d1112"));
    g.setColorAt(1, QColor("#090d0f"));
    p.fillRect(QRectF(0, 0, w, h), g);
    if (state.world) {
      halo(center, h * .68, rgba(0x39434644));
      return;
    }
    halo({x - r * 1.55, y - 260}, r * .95, rgba(0x95a3a32f));
    halo({x + r * 1.5, y - 224}, r * .92, rgba(0xa4ada630));
    halo({x + r * 1.5, y + 300}, r * .68, rgba(0x73787129));
    return;
  }
  if (state.world)
    return;
  double q = r / 400;
  for (int side : {0, 1}) {
    auto deg = [=](double a) { return side ? 180 - a : a; };
    for (auto v : ornaments)
      arc(p, center, v.r * q, deg(side ? v.b : v.a), deg(side ? v.a : v.b),
          rgba(v.c), v.width * q);
    for (double a : {-54., -31., 23., 42.}) {
      line(p, orbit(450 * q, deg(a)), orbit(810 * q, deg(a)), rgba(0xa0b4b438),
           1.4);
      line(p, orbit(460 * q, deg(a) + .55), orbit(737 * q, deg(a) + .55),
           rgba(0x94a8a522), .95);
      plus(p, orbit(738 * q, deg(a)), 6, rgba(0xc4c8bf97));
    }
    for (int i = 0; i < 16; i++) {
      double d = deg((side ? 32 : -39) + i * .81);
      line(p, orbit(737 * q, d), orbit((i % 5 ? 743 : 751) * q, d),
           rgba(i % 5 ? 0x9ba49c73 : 0xd4dbd69a));
    }
    for (auto v : bright[side]) {
      double a = deg(side ? v.b : v.a), b = deg(side ? v.a : v.b);
      auto gradient =
          fade(orbit(v.r * q, a), orbit(v.r * q, b),
               {rgba(0xc7d1cf1a), rgba(0xdae5dfba), rgba(0xfefefcec),
                rgba(0xc3cbc569), rgba(0xc7d1cf24)});
      for (double width : {11., 7., 4.5})
        arc(p, center, v.r * q, a, b, rgba(0xb9d0cd0c), width);
      arc(p, center, v.r * q, a, b, gradient, 2.5);
    }
    arc(p, center, 738 * q, side ? 220 : 26, side ? 228 : 34, rgba(0xb9c5c6a8),
        1.7);
    auto pt = orbit(748 * q, deg(side ? 28 : -30));
    dot(p, pt, 6, QColor("#d0b63a"), 1.6);
    diamond(p, pt, QColor("#ffe469"), 2.5);
    p.save();
    p.translate(center);
    p.scale(side ? -q : q, q);
    for (auto pair : {QLineF(306, -326, 618, -368), QLineF(330, 301, 690, 354),
                      QLineF(563, -217, 794, -314)}) {
      auto a = pair.p1(), b = pair.p2();
      QPolygonF ray{a, a + QPointF(76, 0), b - QPointF(92, 0),
                    b + QPointF(0, 6)};
      for (int j = 0; j < 3; ++j) {
        p.setPen(QPen(rgba(j ? 0x89969458 : 0xbac8c694), j ? 1 : 1.4));
        p.drawPolyline(ray.translated(0, 4 * j));
      }
      if (a.y() == -326) {
        auto gradient =
            fade({300, -325}, {620, -363},
                 {rgba(0xe3ece64d), rgba(0xf5f8f3e0), rgba(0xc5dcdc54)});
        for (double width : {9., 5., 1.7}) {
          p.setPen(QPen(width > 2 ? QBrush(rgba(0xc5dcdc12)) : QBrush(gradient),
                        width));
          p.drawPolyline(ray);
        }
        diamond(p, {526, -368}, gold, 4.4);
      }
      plus(p, b + QPointF(0, 10), 5, QColor("#c3cecd"));
    }
    for (auto a : QPolygonF{{270, -408},
                            {566, 337},
                            {410, 352},
                            {674, -168},
                            {725, 73},
                            {497, -379}})
      plus(p, a, 5, rgba(0xd9e0dc8c));
    for (auto v : {QVector3D(525, 386, 5), QVector3D(745, -234, 7),
                   QVector3D(710, 118, 4), QVector3D(824, -70, 4),
                   QVector3D(646, 254, 4)}) {
      dot(p, v.toPointF(), v.z(), rgba(0xbac6bf70));
      dot(p, v.toPointF(), 1.7, Qt::transparent, 1, rgba(0xcdd9d7b0));
    }
    p.restore();
  }
}
void Dial::paintBezel(QPainter &p, double rotation, bool isCentered,
                      double pointer) const {
  const QPointF center(x, y);
  const double f = state.focus;
  if (state.world) {
    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor("#7b9097"), 1));
    p.drawRect(frame);
    if (f < 1) {
      p.save();
      p.setOpacity(1 - f);
      wordmark(p, {x, y + std::max(frameH + 32, 395.)}, 25);
      if (state.leftPane)
        p.fillRect(QRectF(0, y - 360, std::min(348., w * .29), 720),
                   rgba(0x080d10a0));
      if (state.rightPane)
        p.fillRect(QRectF(w - 302, y - 303, 302, 606), rgba(0x080d10a0));
      p.restore();
    }
    return;
  }
  const double a = aperture;
  arc(p, center, a + 19, 0, 360, rgba(0x06090ae8), 40);
  p.save();
  p.setOpacity(1 - f);
  arc(p, center, a + 37, 0, 360, QColor("#101517"), 14);
  arc(p, center, a + 42, 0, 360, rgba(0x85929473), 1.4);
  arc(p, center, a + 30, 0, 360, rgba(0x6c7475a3), 1.2);
  for (auto v : segments)
    arc(p, center, a + v.r, v.a, v.b,
        state.alarm && v.r == 35 ? QColor("#ff5d4c") : rgba(v.c), v.width);
  for (int i : {-143, -37, 25, 152}) {
    p.save();
    p.translate(orbit(a + 49, i));
    p.rotate(i);
    p.setPen(QPen(gold, 2, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
    p.setBrush(rgba(0x171913cc));
    p.drawPolygon(QPolygonF{{-13, 0}, {15, -12}, {15, 12}});
    p.restore();
  }
  p.restore();
  for (int i = 0; i < 360; ++i) {
    double angle = 210 - i + rotation;
    line(p, orbit(a + 2, angle),
         orbit(a + (i % 30 == 0  ? 15
                    : i % 5 == 0 ? 10
                                 : 5),
               angle),
         i % 30 == 0 ? gold : QColor(i % 5 ? "#7a8585" : "#c1c9c6"),
         i % 5 ? .9 : 1.6);
  }
  if (isCentered)
    for (int k = -150; k <= 180; k += 30) {
      auto pt = orbit(a + 20, 210 - k + rotation);
      if (f < .5 && ((std::abs(pt.x() - x) < 173 && pt.y() < y - a - 16) ||
                     (std::abs(std::abs(pt.x() - x) - (a * .70 + 20)) < 115 &&
                      std::abs(pt.y() - y - a * .82 - 19) < 34)))
        continue;
      auto str = QString::number(std::abs(k)) + "°" +
                 (k == 0 || k == 180 ? ""
                  : k < 0            ? "W"
                                     : "E");
      p.fillRect(centered(pt.x(), pt.y(), str.size() * 6.6 + 12, 19),
                 QColor("#0b0e10"));
      text(p, str, pt, 11, QColor("#d6e0df"));
    }
  if (std::isfinite(pointer)) {
    arc(p, center, a + 32, pointer - 8, pointer + 8, rgba(0xffe58935), 10);
    arc(p, center, a + 32, pointer - 8, pointer + 8, gold, 4);
  }
  arc(p, center, a, 0, 360, QColor("#bac8c8"), 1.15);
  if (f < 1) {
    p.save();
    p.setOpacity(1 - f);
    logo(p, {x, y + a + 44});
    p.restore();
  }
}
void Dial::paintConnectors(QPainter &p) const {
  if (state.world || state.focus == 1)
    return;
  for (const auto &item : buttons) {
    if (item.zone == ZoneUI::Single ||
        (item.key >= Command::LeftUp && item.key <= Command::RightDown) ||
        item.opacity < .01)
      continue;
    bool right = item.zone == ZoneUI::Right;
    if (right && state.rightMenu().indexOf(item.key) % 2)
      continue;
    double d = right ? 1 : -1;
    auto start = item.box.center() - QPointF(d * item.box.width() / 2, 0);
    auto tip =
        orbit(aperture + 39,
              qRadiansToDegrees(std::atan2(start.y() - y, start.x() - x)));
    p.save();
    p.setOpacity(item.opacity * (right ? 1 : 1 - state.open));
    QPolygonF wire{start + QPointF(12 * d, 0), start - QPointF(18 * d, 0),
                   tip + QPointF(16 * d, 0), tip};
    for (int off : {-3, 0, 3}) {
      p.setPen(QPen(rgba(off ? 0xb6bcb9a2 : 0xe0e7e1d8), off ? 1 : 1.2));
      p.drawPolyline(wire.translated(0, off));
    }
    dot(p, tip, 3, QColor("#d2d9cf"), 1.2, ink);
    p.restore();
  }
}
} // namespace borelis
