#include "shipdeck.h"
#include "situation.h"
#include <cmath>

namespace borelis {
using namespace art;
using namespace ship;
namespace shipart {
QString roman(int level) {
  return QStringList{"—", "Ⅰ", "Ⅱ", "Ⅲ", "Ⅳ", "Ⅴ"}.value(level, "—");
}
QPainterPath slab(QRectF r) {
  QPainterPath path;
  path.addPolygon(QPolygonF{r.topLeft() + QPointF(13, 0), r.topRight(),
                            r.bottomRight() - QPointF(0, 13),
                            r.bottomRight() - QPointF(13, 0), r.bottomLeft(),
                            r.topLeft() + QPointF(0, 13)});
  path.closeSubpath();
  return path;
}
void plaque(QPainter &p, QRectF box, QColor accent, bool hover = false) {
  fill(p, slab(box),
       fade(box.topLeft(), box.bottomRight(),
            {{34, 43, 46, 252}, {16, 22, 24, 250}, {22, 29, 32, 247}}),
       hover ? white : QColor("#677275"), 1.4);
  auto x = box.left(), y = box.top(), w = box.width();
  fill(p, cut({x + 15, y - 1, w * .25, 4}, 3), accent);
  auto c = accent;
  c.setAlpha(153);
  for (int i = 0; i < 4; i++)
    fill(p, cut({x + w - 59 + i * 10, y + 8, 8, 7}, 4), c);
  line(p, {x + 1, box.bottom() - 38}, {x + 1, box.bottom() - 12}, accent, 3);
}
void vessel(QPainter &p, QPointF pt, double w) {
  p.save();
  p.translate(pt);
  p.scale(w / 94, w / 94);
  for (double j = 0; j <= 56; j += 7)
    line(p, {1, j}, {92, j}, QColor(156, 202, 193, 25));
  for (double j = 0; j <= 91; j += 7)
    line(p, {j, 0}, {j, 57}, QColor(156, 202, 193, 27));
  p.setPen(QPen(QColor("#dbffff"), 1.3));
  p.setBrush(QColor("#8ac9c7"));
  p.drawPolygon(QPolygonF{
      {3, 32}, {68, 32}, {70, 28}, {93, 26}, {82, 43}, {73, 47}, {15, 47}});
  p.setPen(Qt::NoPen);
  p.setBrush(QColor("#2b717a"));
  p.drawPolygon(QPolygonF{{11, 40}, {83, 40}, {73, 47}, {15, 47}});
  p.fillRect(20, 26, 49, 6, QColor("#e1f2f0"));
  p.fillRect(39, 18, 23, 9, QColor("#dae7e7"));
  p.fillRect(36, 14, 29, 5, QColor("#b4d8d7"));
  p.fillRect(26, 16, 8, 11, QColor("#729397"));
  p.fillRect(26, 16, 8, 3, QColor("#fbca38"));
  for (int i = 0; i < 5; i++)
    p.fillRect(39 + i * 5, 15, 3, 2, QColor("#264249"));
  for (int i = 0; i < 9; i++)
    p.fillRect(24 + i * 5, 28, 2, 2, QColor("#2d4a54"));
  line(p, {51, 14}, {51, 1}, white, 1.5);
  line(p, {42, 7}, {58, 7}, white);
  line(p, {14, 31}, {19, 15}, white);
  line(p, {19, 15}, {26, 24}, white);
  line(p, {0, 49}, {93, 49}, QColor("#caeae7"));
  line(p, {12, 53}, {81, 53}, QColor("#638e92"));
  line(p, {24, 57}, {69, 57}, QColor("#487274"));
  p.restore();
}
} // namespace shipart
using namespace shipart;
QString ShipDeck::ownStatus() const {
  if (exercise.book().incident())
    return "本船遇险";
  auto t = exercise.own();
  if (!t)
    return "未设置本船";
  if (t->distress())
    return "遇险 · 外部数据";
  if (t->state.navigation == "航行中")
    return "正常航行";
  return t->state.navigation.isEmpty() ? "状态待核实" : t->state.navigation;
}
void ShipDeck::drawHeader(QPainter &p) {
  const auto &b = exercise.book();
  const auto &s = exercise.scenario;
  auto t = exercise.own();
  auto x = riskBox.x(), u = riskBox.y(), w = riskBox.width(), r = sosBox.x(),
       v = shipBox.y();
  auto accent = b.incident() ? flame : gold;
  auto risk = hit(p, "risk", slab(riskBox), "本船风险评估 · 演练输入");
  plaque(p, riskBox, amber, risk);
  QPointF o(x + 53, u + 54);
  p.setBrush(Qt::NoBrush);
  for (int i = 0; i < 30; i++) {
    p.setPen(QPen(i < 6 * s.level - 1 ? amber : QColor("#455053"), 6,
                  Qt::SolidLine, Qt::FlatCap));
    p.drawArc(centered(o.x(), o.y(), 72, 72), -(135 + i * 9) * 16, -6 * 16);
  }
  text(p, roman(s.level), o, 27, amber, true);
  text(p, "风险", o + QPointF(0, 25), 11, grey, true);
  text(p, scene.sampleMode() ? "风险评估" : "风险评估 · 演练",
       {x + 108, u + 28}, 18, white, true, Qt::AlignLeft, w - 127);
  text(p, s.levelName, {x + 108, u + 55}, 19, amber, true, Qt::AlignLeft,
       w - 135);
  text(p, s.summary, {x + 108, u + 82}, 14, grey, false, Qt::AlignLeft,
       w - 131);
  chevron(p, {x + w - 20, u + 56}, 270, amber, 6);

  auto sos = hit(p, "sos", slab(sosBox),
                 b.incident() ? "查看当前报警" : "模拟遇险报警 · 仅本地演练");
  fill(p, slab(sosBox), QColor("#441c17"), QColor("#ff7d64"), 1.4);
  auto body = slab(sosBox.adjusted(3, 3, -3, -3));
  fill(p, body,
       sos ? fade(sosBox.topLeft(), sosBox.bottomRight(),
                  {QColor("#e84730"), QColor("#b9271b")})
           : fade(sosBox.topLeft(), sosBox.bottomRight(),
                  {QColor("#bc2e21"), QColor("#851c16"), QColor("#551916")}));
  p.save();
  p.setClipPath(body, Qt::IntersectClip);
  for (int i = 0; i < 14; i++)
    line(p, {r + w - 60 + i * 10, u - 2}, {r + w - 130 + i * 10, u + 111},
         QColor(255, 204, 193, 23), 4);
  p.restore();
  icon(p, Glyph::Sos, {r + 48, u + 51}, 46, white);
  line(p, {r + 89, u + 20}, {r + 78, u + 86}, QColor(255, 213, 196, 97));
  text(p, b.progress(), {r + 101, u + 41}, 25, white, true, Qt::AlignLeft,
       w - 130);
  text(p,
       b.incident() ? "演练 · 查看进展 / 补充险情"
                    : "本地演练  ·  点击发送首报",
       {r + 102, u + 74}, w < 300 ? 12 : 14, QColor("#ffcebe"), true,
       Qt::AlignLeft, w - 124);
  chevron(p, {r + w - 19, u + 52}, 270, QColor("#ffbdaa"), 7);

  auto own = hit(p, "self", slab(shipBox), "本船信息");
  plaque(p, shipBox, accent, own);
  vessel(p, {x + 14, v + 26}, 85);
  text(p, t ? t->name : "本船", {x + 110, v + 28}, 20, white, true,
       Qt::AlignLeft, w - 138);
  p.setPen(Qt::NoPen);
  p.setBrush(accent);
  p.drawEllipse(QPointF(x + 116, v + 55), 4., 4.);
  text(p, ownStatus(), {x + 127, v + 55}, 15, accent, true, Qt::AlignLeft,
       w - 160);
  auto speed =
      t ? speedText(t->state.knots) + "  /  " + headingText(t->state.heading)
        : "详情中可设置本船";
  text(p, speed, {x + 110, v + 81}, 14, grey, true, Qt::AlignLeft, w - 120,
       t != nullptr);
  chevron(p, {x + w - 20, v + 53}, 270, white, 5);

  const auto &radio = b.radio;
  auto k = radio.online() ? teal : flame;
  int n = b.pending(), out = radio.queued();
  auto link = hit(p, "network", QRectF(r, v, w, 52), "切换通信方式");
  auto log = hit(p, "comm", QRectF(r, v + 52, w, 54), "通信记录   M");
  plaque(p, commBox, n ? gold : k, link || log);
  icon(p, Glyph::Radio, {r + 30, v + 27}, 26, k);
  auto active = radio.online() ? radio.active() : radio.chosen();
  auto channel =
      active == Channel::Beidou ? QString("北斗") : channelName(active);
  if (radio.chosen() == Channel::Auto && radio.online())
    channel.prepend("自动 · ");
  text(p, channel, {r + 54, v + 28}, 17, link ? k : white, true, Qt::AlignLeft,
       w - 146);
  text(p, radio.online() ? "在线" : "离线", {r + w - 57, v + 28}, 14, k, true,
       Qt::AlignRight);
  for (int i = 0; i < 4; i++)
    p.fillRect(QRectF(r + w - 45 + 6 * i, v + 31 - i * 4, 4, 6 + i * 4),
               !radio.online() && i == 3 ? grey : k);
  line(p, {r + 15, v + 52}, {r + w - 15, v + 52}, QColor("#506064"));
  icon(p, Glyph::Mail, {r + 30, v + 79}, 22, n ? gold : white);
  text(p, "通信记录", {r + 54, v + 79}, 16, log ? gold : white, true,
       Qt::AlignLeft);
  QString caption;
  if (n)
    caption =
        (b.unread() ? QString("未读 %1  /  ").arg(b.unread()) : QString()) +
        QString("待应答 %1").arg(n);
  else if (out)
    caption = QString("待发送 %1").arg(out);
  text(p, caption, {r + w - 37, v + 79}, w < 300 ? 13 : 14, gold, true,
       Qt::AlignRight, w - 158);
  chevron(p, {r + w - 21, v + 79}, 270, white, 5);
}
void ShipDeck::drawCompact(QPainter &p) {
  const auto &b = exercise.book();
  auto c = cut(commBox, 8), a = cut(sosBox, 8);
  auto hover = hit(p, "comm", c, "通信记录   M");
  fill(p, c, hover ? QColor("#344345") : QColor(17, 26, 29, 234),
       QColor("#739393"));
  auto x = commBox.x(), y = commBox.center().y();
  icon(p, Glyph::Mail, {x + 24, y}, 19, b.unread() ? gold : teal);
  text(p,
       b.pending() ? QString("待应答  %1").arg(b.pending())
                   : QString("通信记录"),
       {x + 43, y}, 15, white, true, Qt::AlignLeft);
  hover = hit(p, "sos", a, "本地演练报警");
  fill(p, a, QColor(hover ? "#d6412d" : "#a3281d"), QColor("#fa8777"));
  icon(p, Glyph::Sos, {sosBox.x() + 26, y}, 19, white);
  text(p, b.incident() ? b.progress() : "演练报警", {sosBox.x() + 47, y}, 16,
       white, true, Qt::AlignLeft, 113);
}
void ShipDeck::drawNotice(QPainter &p) {
  auto &book = exercise.book();
  auto j = book.request(displayedCard);
  if (!j)
    return;
  p.save();
  p.setOpacity(notice.value);
  live = notice.goal && notice.value > .96;
  auto r = noticeBox.x(), y = noticeBox.y(), w = noticeBox.width();
  plaque(p, noticeBox, gold);
  p.fillRect(QRectF(r + 1, y + 17, 3, 139), gold);
  diamond(p, {r + 26, y + 31}, gold, 7);
  text(p, j->shore ? "救援请求" : "他船求援", {r + 44, y + 31}, 19, gold, true,
       Qt::AlignLeft);
  text(p, utcText(book.radio.find(j->original)->utc) + " UTC",
       {r + w - 17, y + 32}, 13, grey, false, Qt::AlignRight);
  text(p, j->from + "   /   " + j->name, {r + 19, y + 68}, 17, white, true,
       Qt::AlignLeft, w - 36);
  text(p, j->help, {r + 19, y + 96}, 15, grey, false, Qt::AlignLeft, w - 36);
  auto half = (w - 44) / 2;
  for (int i = 0; i < 2; i++) {
    auto x = r + 17 + i * (half + 10);
    auto shape = cut({x, y + 119, half, 41}, 6);
    auto hover = hit(p, i ? "laterCard" : "readCard", shape);
    fill(p, shape,
         hover ? white
         : i   ? QColor("#253035")
               : gold,
         i ? QColor("#57676b") : gold);
    text(p, i ? "稍后处理" : "查看详情", {x + half / 2, y + 140}, 16,
         i && !hover ? white : ink, true);
  }
  p.restore();
  live = true;
}
} // namespace borelis
