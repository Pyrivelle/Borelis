#include "shipsheet.h"
#include "situation.h"

namespace borelis {
using namespace art;
using namespace ship;
using namespace shipart;
using P = SheetPage;
void Sheet::button(QString key, QString label, double y, QColor color, int half,
                   bool enabled, double h) const {
  double width = half ? (w - 37) * .5 : w - 30,
         x = half == 2 ? w * .5 + 3.5 : 15;
  auto path = cut({x, y, width, h}, 5);
  auto hover = enabled && deck.hit(p, key, path, label);
  fill(p, path,
       !enabled          ? QColor("#22292a")
       : hover           ? white
       : color.isValid() ? color
                         : QColor("#222d31"),
       !enabled          ? QColor("#434d50")
       : color.isValid() ? color
                         : QColor("#536469"));
  int px = 15;
  while (px > 11 &&
         QFontMetricsF(art::font(px, true)).horizontalAdvance(label) >
             width - 11)
    --px;
  text(p, label, {x + width * .5, y + h * .5}, px,
       !enabled                   ? QColor("#88908f")
       : hover || color.isValid() ? ink
                                  : white,
       true, Qt::AlignHCenter, width - 10);
}
void Sheet::kv(QString key, QString value, double y, QColor color) const {
  text(p, key, {17, y}, 14, grey, false, Qt::AlignLeft, 76);
  end(value, y, color, w < 288 ? 14 : 15, w - 95);
}
void Sheet::tag(QString value, double y, QColor color, double width) const {
  text(p, value, {17, y}, 16, color.isValid() ? color : accent, true,
       Qt::AlignLeft, width ? width : w - 34);
}
void Sheet::copy(QString value, double y, QColor color) const {
  text(p, value, {17, y}, 14, color, false, Qt::AlignLeft, w - 34);
}
void Sheet::end(QString value, double y, QColor color, double size,
                double width) const {
  text(p, value, {w - 17, y}, size, color, true, Qt::AlignRight,
       width ? width : w - 34);
}
void Sheet::sep(double y) const {
  line(p, {16, y}, {w - 16, y}, QColor("#3e4b4e"));
}
void Sheet::dot(QPointF o, double r, QColor edge, QColor color,
                double stroke) const {
  p.setPen(QPen(edge, stroke));
  p.setBrush(color.isValid() ? QBrush(color) : QBrush(Qt::NoBrush));
  p.drawEllipse(o, r, r);
}
void ShipDeck::drawSheet(QPainter &p, bool left) {
  auto &side = left ? lhs : rhs;
  auto box = left ? leftBox : rightBox;
  auto w = box.width();
  const auto &b = exercise.book();
  auto page = side.displayed;
  QString title;
  QColor color = left ? (b.incident() ? flame : gold) : teal;
  switch (page) {
  case P::Profile:
    title = "本船信息";
    break;
  case P::Risk:
    title = "风险评估";
    color = amber;
    break;
  case P::Checklist:
    title = "辅助决策";
    break;
  case P::Job:
    title = (!reading.isEmpty() && reading == b.task) ? "当前任务" : "救援请求";
    color = gold;
    break;
  case P::Decline:
    title = "无法参与救援";
    break;
  case P::Demo:
    title = "演练控制";
    color = gold;
    break;
  case P::Log:
    title = "通信记录";
    if (b.pending())
      color = gold;
    break;
  case P::Packet:
    title = "通信详情";
    break;
  case P::Network:
    title = "通信方式";
    break;
  case P::Progress:
    title = "本船遇险";
    color = flame;
    break;
  case P::Supplement:
    title = "补充险情";
    color = flame;
    break;
  case P::End:
    title = "结束遇险演练";
    color = flame;
    break;
  case P::Reset:
    title = "重置演练";
    break;
  default:
    return;
  }
  p.save();
  p.setOpacity(side.value);
  p.translate(box.topLeft());
  p.scale(1, box.height() / 604.);
  live = side.goal && side.value > .97;
  fill(p, slab({0, 0, w, 604}), QColor(16, 23, 26, 251), QColor("#687477"),
       1.4);
  line(p, {15, 1}, {w - 1, 1}, color, 3);
  p.fillRect(QRectF(10, 16, 4, 23), color);
  text(p, title, {25, 28}, 20, white, true, Qt::AlignLeft, w - 72);
  line(p, {14, 55}, {w - 14, 55}, QColor("#516064"));
  auto over = hit(p, left ? "closeLeft" : "closeRight",
                  QRectF(w - 48, 4, 46, 46), "收起");
  icon(p, Glyph::Close, {w - 24, 28}, 20, over ? color : white);
  Sheet sheet{*this, p, w, page, color};
  if (left)
    drawLeft(sheet);
  else
    drawRight(sheet);
  p.restore();
  live = true;
}
void ShipDeck::drawLeft(Sheet &s) {
  auto &p = s.p;
  auto w = s.w;
  const auto &b = exercise.book();
  const auto &scenario = exercise.scenario;
  auto self = exercise.own();
  if (s.page == P::Profile) {
    vessel(p, {w / 2 - 69, 80}, 138);
    text(p, self ? self->name : "未设置本船", {w / 2, 195}, 24, white, true,
         Qt::AlignHCenter, w - 35);
    if (!self) {
      s.copy("可在船舶详情中设置本船。", 258);
      s.copy("按 D 可载入独立演练样例。", 292);
      return;
    }
    s.kv("船型", self->shipClass, 245);
    s.kv("MMSI", self->mmsi.isEmpty() ? "待核实" : self->mmsi, 283);
    s.kv("位置", ship::position(self), 321);
    s.kv("在船",
         self->crew > 0 ? QString::number(self->crew) + " 人" : "待核实", 359);
    s.kv("状态", ownStatus(), 397, s.accent);
    s.sep(423);
    s.kv("航速", speedText(self->state.knots), 452);
    s.kv("航向", headingText(self->state.heading), 488);
    s.button("locate", "定位本船", 540, gold);
    return;
  }
  if (s.page == P::Risk) {
    s.tag("当前风险等级", 88);
    text(p, roman(scenario.level) + "  " + scenario.levelName, {w / 2, 149}, 26,
         amber, true);
    s.sep(202);
    QStringList labels{"海冰环境", "气象条件", "船舶状态", "救援可达性"};
    for (int i = 0; i < 4; i++) {
      double y = 243 + i * 52;
      text(p, labels[i], {17, y}, 15, white, true, Qt::AlignLeft);
      for (int k = 0; k < 5; k++)
        fill(p, cut({w - 146 + k * 26, y - 7, 22, 14}, 3),
             k < scenario.scores.value(i) ? (k < 2   ? teal
                                             : k < 4 ? amber
                                                     : flame)
                                          : QColor("#324042"));
    }
    s.sep(436);
    s.copy("风险等级与分项均为演练输入。", 466);
    s.copy("实际冰情请使用海图冰情查询。", 494);
    s.button("locate", "定位本船", 539, gold, 0, self != nullptr);
    return;
  }
  if (s.page == P::Checklist) {
    auto e = b.incident();
    if (!e)
      return;
    s.tag("人员自保核对", 86, white);
    s.end(QString("%1 / 6").arg(e->done.size()), 86, teal, 16);
    for (int i = 0; i < checks.size(); ++i) {
      double y = 112 + i * 70;
      bool ok = e->done.contains(i);
      auto rect = QRectF(15, y, w - 30, 62);
      auto over = s.hit("check" + QString::number(i), rect, checks.at(i));
      p.fillRect(rect, QColor(over ? "#304349" : "#1d292d"));
      p.setPen(QPen(ok ? teal : grey, 1));
      p.setBrush(ok ? teal : ink);
      p.drawRect(QRectF(28, y + 21, 19, 19));
      if (ok)
        icon(p, Glyph::Tick, {38, y + 30}, 16, ink);
      text(p, checks.at(i), {62, y + 19}, 16, ok ? teal : white, true,
           Qt::AlignLeft);
      text(p, checkNotes.at(i), {62, y + 43}, 14, grey, false, Qt::AlignLeft,
           w - 81);
    }
    s.sep(544);
    s.copy("演练清单 · 处置内容待本船核对", 568);
    return;
  }
  auto j = b.request(reading);
  if (!j)
    return;
  auto &radio = b.radio;
  if (s.page == P::Decline) {
    s.tag(j->name + "   /   选择原因", 92, white);
    for (int i = 0; i < reasons.size(); ++i)
      s.button("reason" + QString::number(i), reasons.at(i), 127 + i * 57,
               i == reason ? gold : QColor());
    s.copy("应答对象  ·  " + j->from, 445);
    s.button("denyConfirm", radio.online() ? "确认并发送" : "确认并等待补发",
             482, gold, 0, reason >= 0);
    s.button("reconsider", "返回请求", 539);
    return;
  }
  auto q = radio.find(j->original), a = radio.find(j->answer);
  auto t = scene.manager.find(j->target);
  auto estimate = exercise.estimate(*j);
  auto pending = j->pending();
  auto replyQueued = a && a->delivery == Delivery::Queued;
  auto over = s.hit("original", {14, 62, w - 28, 47}, "查看来信原文和通信详情");
  s.tag(j->from, 88, over ? gold : grey, w - 156);
  s.end(utcText(q->utc) + " UTC", 88, over ? gold : grey, 13);
  text(p, j->name, {17, 126}, 25, white, true, Qt::AlignLeft, w - 135);
  s.end(decisionName(j->decision), 126, pending ? gold : teal, 15);
  QStringList labels{"已送达", "已阅", pending ? "待应答" : "已决定"};
  for (int i = 0; i < 3; i++) {
    double x = 19 + i * ((w - 93) / 2);
    auto color = i == 2 && pending ? gold : teal;
    if (i < 2)
      line(p, {x + 58, 166}, {x + (w - 93) / 2 - 10, 166}, QColor("#50605e"),
           1.5);
    s.dot({x + 3, 166}, 3, color, color, 1);
    text(p, labels.at(i), {x + 14, 166}, 13, color, true, Qt::AlignLeft);
  }
  s.sep(189);
  s.kv("遇险位置", ship::position(t), 212);
  s.kv("险情", j->cause, 244, flame);
  s.kv("所需协助", j->help, 276);
  s.sep(297);
  s.kv("直线距离", estimate.distance(), 319);
  s.kv("预计航时", estimate.duration(), 350, gold);
  s.copy(self && estimate.minutes
             ? "按本船 " + speedText(self->state.knots) + " 直线估算，未计冰况"
             : "船位或航速待核实，未计冰况",
         378);
  s.button("pair", "同屏查看两船", 400, {}, 0,
           estimate.nauticalMiles.has_value(), 36);
  if (pending) {
    bool blocked = b.incident() || !b.task.isEmpty();
    s.button("accept",
             blocked ? (b.incident() ? "本船遇险，暂停接受" : "已有协助任务")
             : radio.online() ? "接受救援请求"
                              : "接受并等待补发",
             453, gold, 0, !blocked, 49);
    s.button("deny", "无法参与", 516, {}, 1);
    s.button("later", "稍后决定", 516, {}, 2);
    auto receipt = radio.find(j->receipt);
    auto status = receipt ? deliveryName(receipt->delivery) : QString("待核实");
    s.copy("已阅回执 · " + status, 580, radio.online() ? grey : amber);
  } else {
    s.kv("应答",
         replyQueued ? "应答待补发"
         : a         ? deliveryName(a->delivery)
                     : QString("待核实"),
         469, replyQueued ? gold : teal);
    s.copy(!j->reason.isEmpty() ? j->reason
           : j->interruption    ? "本船遇险，原协助任务已中断。"
                                : "已加入当前任务，保持正常航行。",
           507);
    s.button("original", "来信原文", 539, {}, 1);
    s.button("viewReply", "查看应答记录", 539, teal, 2);
  }
  if (pending) {
    auto raw =
        s.hit("original", {w - 105, 563, 92, 34}, "查看来信、双方及链路");
    s.end("来信原文 ›", 580, raw ? white : teal, 13);
  }
}
} // namespace borelis
