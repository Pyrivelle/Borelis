#include "console.h"

namespace borelis {
using namespace art;
using C = Command;
void Console::drawCategory(QPainter &p, const ButtonShape &b) const {
  auto &s = dial.state;
  int i = s.leftMenu().indexOf(b.key);
  auto item = spec(b.key);
  auto at = b.box.center();
  double w = b.box.width(), h = b.box.height(), open = s.open;
  double tilt = (i - s.leftScroll - 1.5);
  bool selected = s.active == i && open > .08, alarm = b.key == C::Distress;
  drawFace(p, b.path, b.box, selected || (b.key == pressed && !moved),
           b.key == hot);
  auto count =
      indexOf(b.key) < 0 ? QString() : QString::number(targets->count(b.key));
  p.translate(at);
  if (open < .66) {
    icon(p, item.icon, {0, -14}, 40 - open * 15,
         alarm ? QColor("#c83e2c") : QColor("#1d2528"));
    text(p, item.label, {0, 24 - open * 5}, 19, ink, true);
    auto pt =
        QPointF(w * .5 - 26 - (s.world ? 0 : tilt * h * .085), -h * .5 + 17);
    if (alarm) {
      diamond(p, pt, QColor("#a33223"), 15);
      diamond(p, pt, QColor("#e7442d"), 13);
    } else if (!count.isEmpty())
      count = count.rightJustified(2, '0');
    text(p, count, pt + QPointF(0, 1), count.size() > 3 ? 11 : 14,
         alarm ? white : QColor("#4e5c60"), true, Qt::AlignHCenter, 55, true);
    chevron(p, {-w * .5 + 25, 0}, 270, QColor(68, 81, 86, 155), 5.5);
  } else {
    icon(p, item.icon, {-w * .5 + 33, 0}, 25, alarm ? QColor("#bf3528") : ink);
    text(p, item.label, {-w * .5 + 59, 0}, 17, ink, true, Qt::AlignLeft);
    QPointF pt(w * .5 - 67, 0);
    if (alarm)
      diamond(p, pt, QColor("#cd3d2a"), 13);
    text(p, count, pt, count.size() > 3 ? 12 : 15, alarm ? white : ink, true,
         Qt::AlignHCenter, 56, true);
    chevron(p, {w * .5 - 26, 0}, selected ? 180 : 0, ink, 7);
  }
}
void Console::drawTool(QPainter &p, const ButtonShape &b) const {
  int idx = dial.state.rightMenu().indexOf(b.key);
  auto item = spec(b.key);
  auto w = b.box.width(), h = b.box.height();
  bool toggle = b.key >= C::IceLayer && b.key <= C::Symbols;
  bool on = isActive(b.key);
  bool active = (!toggle && on) || (b.key == pressed && !moved);
  drawFace(p, b.path, b.box, active, b.key == hot);
  p.translate(b.box.center());
  icon(p, item.icon, {0, -13}, 34, toggle && !on ? QColor("#738083") : ink);
  text(p, item.label, {0, 23}, 17, ink, true, Qt::AlignHCenter, w - 15);
  if (toggle) {
    auto s = idx / 2 - dial.state.rightScroll - 1.5;
    auto pt = QPointF(w * .5 - 15 + (dial.state.world ? 0 : s * h * .08),
                      -h * .5 + 12);
    diamond(p, pt, QColor("#1f292b"), 6.5);
    diamond(p, pt, on ? gold : QColor("#5a6363"), 4);
  }
}
void Console::drawSingle(QPainter &p, const ButtonShape &b) const {
  bool hover = b.key == hot || (pressed == b.key && !moved);
  auto pos = b.box.center();
  auto w = b.box.width();
  if (b.key == C::Demo)
    return;
  if (b.key == C::Play) {
    p.translate(dial.x, pos.y());
    fill(p, cut({-158, -22, 316, 44}, 12), QColor(13, 17, 20, 238),
         QColor(129, 136, 134, 184), 1.3);
    bool demo = hot == C::Demo || pressed == C::Demo;
    fill(p, cut({-150, -17, 64, 34}, 9), demo ? gold : QColor("#34393a"));
    text(p, "演练", {-125, 0}, 15, demo ? ink : gold, true);
    chevron(p, {-103, 1}, 0, demo ? ink : gold, 4);
    auto stamp = QDateTime::fromMSecsSinceEpoch(scene.manager.snapshot().utcMs,
                                                QTimeZone::UTC);
    text(p, stamp.toString("HH:mm:ss"), {-29, 0}, 19, white, true,
         Qt::AlignHCenter, 100, true);
    text(p, "UTC", {36, 1}, 12, grey, true);
    p.setPen(Qt::NoPen);
    p.setBrush(hover ? gold : white);
    p.drawEllipse(QPointF(73, 0), 14, 14);
    icon(p, scene.running() ? Glyph::Pause : Glyph::Play, {73, 0}, 16, ink);
    return;
  }
  if (b.key == C::Rate) {
    p.translate(dial.x, pos.y());
    fill(p, cut({96, -17, 55, 34}, 9), hover ? gold : QColor("#3d3f34"));
    text(p, QString::number(scene.multiplier) + "×", {123, 1}, 15,
         hover ? ink : gold, true);
    return;
  }
  if (b.key == C::Cancel) {
    fill(p, b.path, QColor(15, 23, 28, 242), hover ? white : gold, 1.5);
    text(p, prompt, pos - QPointF(10, 0), 15, white, true, Qt::AlignHCenter,
         w - 56);
    icon(p, Glyph::Close, pos + QPointF(w * .5 - 26, 0), 16, gold);
    return;
  }
  if (b.key == C::Zero || (b.key == C::Switch && w == 200)) {
    bool toggle = b.key == C::Switch;
    fill(p, b.path, QColor("#0b0f11"), QColor(toggle ? "#e5c53c" : "#93a09c"),
         1.3);
    p.translate(pos);
    fill(p, cut({-95, -22, 190, 44}, 12),
         hover    ? white
         : toggle ? gold
                  : QColor("#1b2225"));
    if (toggle) {
      icon(p, Glyph::Globe, {-63, 0}, 25, ink);
      text(p, "世界展开图", {0, 0}, 17, ink, true);
      icon(p, Glyph::Arrow, {62, 0}, 20, ink);
    } else {
      auto cam = map->camera();
      auto digits =
          QString("%1°").arg(qRound(cam.rotation) % 360, 3, 10, QChar('0'));
      icon(p, Glyph::Reset, {-61, 0}, 21, hover ? ink : gold);
      text(p, digits, {-18, 1}, 17, hover ? ink : white, true, Qt::AlignHCenter,
           60, true);
      line(p, {14, -10}, {9, 10}, QColor("#7d8686"));
      text(p, QString::number(cam.zoom, 'f', 1) + "×", {46, 1}, 15,
           hover ? ink : white, true, Qt::AlignHCenter, 68, true);
    }
    return;
  }
  auto glyph = Glyph::Reset;
  QString title = "视图复位";
  switch (b.key) {
  case C::Switch:
    glyph = map->isWorld() ? Glyph::Polar : Glyph::Globe;
    title = map->isWorld() ? "北极圆图" : "世界展开图";
    break;
  case C::WorldList:
    glyph = Glyph::List;
    title = dial.state.leftPane ? "收起列表" : "目标列表";
    break;
  case C::WorldTools:
    glyph = Glyph::Layers;
    title = dial.state.rightPane ? "收起工具" : "常用工具";
    break;
  case C::Overview:
    glyph = Glyph::Back;
    title = "返回总览";
    break;
  case C::Latest:
    glyph = Glyph::Back;
    title = "返回最新";
    break;
  default:
    break;
  }
  bool primary = b.key == C::Switch || b.key == C::Latest;
  fill(p, b.path,
       hover     ? white
       : primary ? gold
                 : QColor(22, 29, 32, 248),
       QColor(primary ? "#746325" : "#94a3a7"), 1.3);
  icon(p, glyph, {b.box.left() + (b.key == C::Latest ? 18 : 27), pos.y()}, 20,
       hover || primary ? ink : gold);
  text(p, title, pos + QPointF(13, 0), 16, hover || primary ? ink : white,
       true);
}
} // namespace borelis
