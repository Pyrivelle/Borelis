#include "shipsheet.h"
#include "situation.h"
#include <QTextLayout>

namespace borelis {
using namespace art;
using namespace ship;
using namespace shipart;
using P = SheetPage;
namespace {
QStringList lines(QString body, double width) {
  QStringList result;
  for (auto &paragraph : body.split('\n')) {
    QTextLayout layout(paragraph, art::font(15));
    QTextOption opt;
    opt.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(opt);
    layout.beginLayout();
    while (true) {
      auto row = layout.createLine();
      if (!row.isValid())
        break;
      row.setLineWidth(width);
      result.append(paragraph.mid(row.textStart(), row.textLength()));
    }
    layout.endLayout();
  }
  return result;
}
} // namespace
void ShipDeck::drawRight(Sheet &s) {
  auto &p = s.p;
  auto w = s.w;
  const auto &b = exercise.book();
  const auto &radio = b.radio;
  auto e = b.incident();
  bool online = radio.online();
  auto channel = online ? channelName(radio.active()) : QString("离线");
  if (s.page == P::Demo) {
    s.tag("本地模拟  /  不对外发送", 83);
    s.kv("当前通信", channel, 119, online ? teal : flame);
    s.kv("待发消息", QString::number(radio.queued()) + " 条", 150);
    auto restore = !radio.available(Channel::Auto);
    s.button("link", restore ? "恢复全部链路" : "断开全部链路", 175,
             restore ? teal : QColor());
    s.sep(238);
    s.tag("接收救援请求", 264);
    for (int i = 0; i < 2; i++) {
      auto t = exercise.counterpart(i);
      const auto &seed = exercise.scenario.requests.at(i);
      auto existing = b.request(seed.id);
      auto title = existing ? "查看" + existing->name + "请求"
                            : (seed.shore ? "岸基请求 · " : "他船求援 · ") +
                                  (t ? t->name : "未匹配");
      s.button(i ? "direct" : "shore", title + (i ? "    J" : "    K"),
               286 + i * 53, i ? QColor() : gold, 0,
               existing || (online && t && exercise.own()));
    }
    s.sep(399);
    auto canAck = e && radio.find(e->first)->delivery == Delivery::Delivered &&
                  !e->acknowledged && online;
    s.button("ack", e && e->acknowledged ? "岸基已接警" : "模拟岸基接警", 421,
             teal, 0, canAck);
    auto sampleName = scene.manager.find(exercise.scenario.own);
    QString caption =
        scene.sampleMode() ? "退出样例，返回原数据" : "载入独立演练样例";
    if (!scene.sampleMode() && sampleName)
      caption += " · " + sampleName->name;
    s.button("sample", caption, 484);
    s.button("resetDemo", "重置本轮演练", 540);
  } else if (s.page == P::Network) {
    s.tag("当前链路", 86, grey);
    s.end(channel, 86, online ? teal : flame, 16);
    for (int i = 0; i < 5; i++) {
      double y = 118 + 61 * i;
      auto c = Channel(i);
      bool chosen = radio.chosen() == c, ok = radio.available(c);
      auto shape = cut({15, y, w - 30, 51}, 6);
      auto over = hit(p, "channel" + QString::number(i), shape, channelName(c));
      fill(p, shape,
           QColor(over     ? "#32474b"
                  : chosen ? "#173f40"
                           : "#1e292d"),
           chosen ? teal : QColor("#445459"));
      s.dot({37, y + 26}, 7, chosen ? teal : grey);
      if (chosen)
        s.dot({37, y + 26}, 3.5, teal, teal, 1);
      text(p, channelName(c), {57, y + 26}, 16, chosen ? teal : white, true,
           Qt::AlignLeft);
      bool used = chosen || radio.active() == c;
      text(p,
           !ok    ? "断开"
           : used ? "使用中"
                  : "可用",
           {w - 28, y + 26}, 14,
           !ok    ? flame
           : used ? teal
                  : grey,
           false, Qt::AlignRight);
    }
    s.kv("等待补发", QString::number(radio.queued()) + " 条", 444);
    QString caption =
        radio.chosen() == Channel::Auto
            ? (online ? QString("模拟全部断开") : QString("恢复全部链路"))
            : (online ? "断开" : "恢复") + channelName(radio.chosen());
    s.button("toggleOne", caption, 473);
    s.button("records", "通信记录", 540, teal);
  } else if (s.page == P::Log || s.page == P::Packet)
    drawHistory(s);
  else if (s.page == P::End || s.page == P::Reset) {
    bool reset = s.page == P::Reset;
    s.tag(reset ? "清空本船当前演练记录？" : "确认结束本船遇险演练？", 134,
          white);
    s.copy(reset ? "将清空本船演练记录及待发消息。"
                 : "报警记录将保留在通信记录中。",
           186);
    s.button("confirm", reset ? "确认重置" : "确认结束", 400, gold);
    s.button("return", "返回", 457);
  } else if (e)
    drawReport(s);
}
void ShipDeck::drawHistory(Sheet &s) {
  auto &p = s.p;
  auto w = s.w;
  const auto &b = exercise.book();
  const auto &radio = b.radio;
  if (s.page == P::Packet) {
    auto m = radio.find(packet);
    if (!m)
      return;
    s.tag((m->incoming ? "收  /  " : "发  /  ") + m->title, 88, white);
    s.kv("发送方", m->sender, 124);
    s.kv("接收方", m->recipient, 158);
    s.kv("时间", utcText(m->utc, true) + " UTC", 192);
    s.kv("通信方式",
         m->via == Channel::None ? "等待可用链路" : channelName(m->via), 226);
    auto state = deliveryName(m->delivery);
    if (m->kind == MessageKind::Request) {
      auto j = b.request(m->correlation);
      if (j)
        state += j->pending() ? (j->read() ? " · 已阅 · 待应答" : " · 未读")
                              : " · 已阅 · 已决定";
    }
    s.kv("状态", state, 260, m->delivery == Delivery::Queued ? gold : teal);
    s.sep(284);
    auto content = lines(m->body, w - 40);
    packetLines = content.size();
    for (int i = 0; i < 8 && packetOffset + i < packetLines; i++)
      text(p, content[packetOffset + i], {18, 308 + i * 24.}, 15, white, false,
           Qt::AlignLeft, w - 36);
    if (packetLines > 8) {
      s.button("newer", "上移", 495, {}, 1, packetOffset > 0, 32);
      s.button("older", "下移", 495, {}, 2, packetOffset + 8 < packetLines, 32);
    }
    s.button("return", "返回", 538);
    return;
  }
  auto rows = b.timeline();
  int n = b.pending();
  if (rows.isEmpty()) {
    s.tag("暂无通信记录", 103);
    s.copy("通过演练控制模拟来信。", 149);
  } else {
    int start = std::clamp(firstRow, 0, std::max(0, int(rows.size()) - 5));
    QString caption =
        n ? QString("未读 %1  ·  待应答 %2").arg(b.unread()).arg(n)
          : QString("最近通信");
    text(p, caption, {16, 82}, 15, n ? gold : grey, true, Qt::AlignLeft,
         w - 133);
    s.end(radio.online() ? channelName(radio.active())
                         : QString("离线 · %1 条待发").arg(radio.queued()),
          82, radio.online() ? teal : flame, 14, 112);
    for (int i = 0; i < 5 && start + i < rows.size(); i++) {
      auto q = radio.find(rows.at(start + i));
      auto j =
          q->kind == MessageKind::Request ? b.request(q->correlation) : nullptr;
      bool pinned = j && j->pending();
      auto k = pinned ? gold : q->incoming ? blue : teal;
      double y = 106 + i * 72;
      auto box = QRectF(14, y, w - 28, 66);
      auto over = s.hit("msg" + QString::number(q->id), box, q->title);
      p.fillRect(box, QColor(over     ? "#304449"
                             : pinned ? "#393524"
                                      : "#1b262a"));
      p.fillRect(QRectF(14, y, 3, 66), k);
      text(p,
           (q->incoming ? "↙  " : "↗  ") +
               (q->incoming ? q->sender : q->recipient),
           {26, y + 18}, 14, k, true, Qt::AlignLeft, w - 113);
      text(p, utcText(q->utc), {w - 24, y + 18}, 13, grey, false,
           Qt::AlignRight, 80, true);
      QString status = deliveryName(q->delivery);
      if (j)
        status = pinned ? (j->read() ? "待应答" : "未读")
                 : radio.find(j->answer)->delivery == Delivery::Queued
                     ? "应答待补发"
                     : decisionName(j->decision);
      text(p, q->title, {26, y + 44}, 15, white, true, Qt::AlignLeft, w - 121);
      text(p, status, {w - 24, y + 44}, 13,
           pinned || q->delivery == Delivery::Queued ? gold : grey, false,
           Qt::AlignRight, 80);
    }
    if (rows.size() > 5) {
      s.button("newer", "较新记录", 471, {}, 1, start > 0, 36);
      s.button("older", "更早记录", 471, {}, 2, start + 5 < rows.size(), 36);
    }
  }
  s.button("demo", "演练控制", 538, {}, 1);
  s.button("network", "通信方式", 538, teal, 2);
}
void ShipDeck::drawReport(Sheet &s) {
  auto &p = s.p;
  auto w = s.w;
  const auto &b = exercise.book();
  const auto &radio = b.radio;
  auto e = b.incident();
  auto first = radio.find(e->first);
  auto revision = e->latest();
  auto latest = radio.find(revision.message);
  if (s.page == P::Supplement) {
    auto group = [&](const QStringList &items, const QStringList &selected,
                     double y, QString prefix) {
      for (int i = 0; i < items.size(); ++i)
        s.button(prefix + QString::number(i), items.at(i), y + i / 2 * 42,
                 selected.contains(items.at(i)) ? gold : QColor(), 1 + i % 2,
                 true, 35);
    };
    s.tag("遇险原因  /  多选", 83, white);
    group(causes, selectedCauses, 106, "cause");
    s.tag("所需援助  /  多选", 336, white);
    group(needs, selectedNeeds, 359, "need");
    auto same = [](const QStringList &a, const QStringList &b) {
      return a.size() == b.size() &&
             std::all_of(a.cbegin(), a.cend(),
                         [&](auto &v) { return b.contains(v); });
    };
    bool changed = !(selectedCauses.isEmpty() && selectedNeeds.isEmpty()) &&
                   !(same(selectedCauses, revision.causes) &&
                     same(selectedNeeds, revision.needs));
    s.button("saveEdit", radio.online() ? "发送补充信息" : "保存并等待补发",
             542, gold, 0, changed);
    return;
  }
  s.tag(first->sender + "  /  遇险首报", 88, white, w - 144);
  s.end(utcText(first->utc) + " UTC", 88, grey, 13);
  int step = e->acknowledged ? 3 : int(first->delivery);
  QStringList labels{"已生成首报", "已发出", "已送达岸端", "岸基已接警"};
  for (int i = 0; i < 4; i++) {
    double y = 128 + i * 35;
    auto k = i == step ? flame : i < step ? teal : QColor("#526165");
    if (i < 3)
      line(p, {26, y + 6}, {26, y + 30}, i < step ? teal : QColor("#445154"),
           1.5);
    s.dot({26, y}, 5, k, i <= step ? k : ink);
    if (i == step)
      s.dot({26, y}, 9, k, {}, 1);
    auto label = i == 0 && !step ? QString("首报待发送") : labels.at(i);
    if (step == 2 && i == 2)
      label += " · 等待接警";
    text(p, label, {47, y}, 15,
         i == step  ? flame
         : i < step ? white
                    : grey,
         true, Qt::AlignLeft, w - 66);
  }
  s.sep(259);
  s.kv("遇险原因", choices(revision.causes), 291);
  s.kv("所需协助", choices(revision.needs), 327);
  bool more = s.hit("latest", {15, 343, w - 30, 43}, "查看最新消息全文");
  auto caption = latest == first ? QString("首报")
                                 : QString("补报 %1").arg(e->revisions.size());
  s.kv("最新消息", caption + " · " + deliveryName(latest->delivery) + "  ›",
       365,
       more                                   ? white
       : latest->delivery == Delivery::Queued ? gold
                                              : teal);
  s.button("first", "查看首报", 394, {}, 1);
  s.button("append", "补充险情", 394, gold, 2);
  if (!radio.online())
    s.button("network", "切换通信方式", 455);
  else if (e->acknowledged)
    s.button("records", "查看通信记录", 455);
  else
    s.button("ack", "模拟岸基接警", 455, {}, 0, step == 2);
  s.button("finish", "结束本船遇险演练", 539);
}
} // namespace borelis
