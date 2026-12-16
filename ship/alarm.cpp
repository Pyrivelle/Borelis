#include "exercise.h"
#include <cmath>

namespace borelis::ship {
namespace {
QStringList ordered(QStringList values, const QStringList &options) {
  QStringList result;
  for (auto &s : options)
    if (values.contains(s))
      result.append(s);
  return result;
}
} // namespace
FirstReport FirstReport::capture(const Target &self, qint64 stamp) {
  FirstReport report;
  report.owner = self.id;
  report.name = self.name;
  report.mmsi = self.mmsi;
  report.utc = stamp;
  if (std::abs(self.state.ll.x()) <= 180 && std::abs(self.state.ll.y()) <= 90)
    report.ll = self.state.ll;
  if (std::isfinite(self.state.knots) && self.state.knots >= 0)
    report.knots = self.state.knots;
  if (self.crew > 0)
    report.crew = self.crew;
  return report;
}
QString FirstReport::body() const {
  const QString unknown = "待核实";
  auto speed = knots ? speedText(*knots) : unknown;
  auto people = crew ? QString::number(*crew) + " 人" : unknown;
  return QStringList{(name.isEmpty() ? unknown : name) + "  ·  MMSI " +
                         (mmsi.isEmpty() ? unknown : mmsi),
                     utcText(utc, true) + " UTC",
                     "船位  " + (ll ? positionText(*ll, 5) : unknown),
                     "航速  " + speed + "    在船  " + people,
                     "遇险原因  待补充",
                     "所需协助  待补充"}
      .join('\n');
}
bool Exercise::alarm() {
  auto self = own();
  auto &b = current();
  if (!self || b.incident())
    return false;
  Incident event;
  event.id = QString("incident/%1").arg(sequence + 1);
  event.snapshot = FirstReport::capture(*self, manager.snapshot().utcMs);
  event.first = send(MessageKind::FirstReport, event.id, scenario.shore,
                     "本船遇险，请求救援", event.snapshot.body());
  if (!event.first)
    return false;
  b.events.insert(event.id, event);
  b.alarm = event.id;
  if (!b.task.isEmpty()) {
    auto &j = b.requests[b.task];
    j.interruption = send(MessageKind::Interrupt, j.id, j.from, "协助中断",
                          "本船遇险，无法继续协助" + j.name + "，请重新协调。");
    j.decision = Decision::Interrupted;
    b.task.clear();
  }
  return true;
}
bool Exercise::revise(QStringList selected, QStringList requested) {
  auto &b = current();
  if (!own() || !b.incident())
    return false;
  auto &e = b.events[b.alarm];
  Revision r{0, ordered(selected, causes), ordered(requested, needs)};
  auto last = e.latest();
  if ((r.causes.isEmpty() && r.needs.isEmpty()) ||
      (r.causes == last.causes && r.needs == last.needs))
    return false;
  r.message =
      send(MessageKind::Revision, e.id, scenario.shore, "补充险情与需求",
           "险情  " + choices(r.causes) + "\n需求  " + choices(r.needs));
  if (!r.message)
    return false;
  e.revisions.append(r);
  return true;
}
bool Exercise::acknowledge() {
  auto &b = current();
  if (!own() || !b.incident() || !b.radio.online())
    return false;
  auto &e = b.events[b.alarm];
  if (e.acknowledged || b.radio.find(e.first)->delivery != Delivery::Delivered)
    return false;
  e.acknowledged =
      send(MessageKind::AcceptedAlarm, e.id, scenario.shore, "岸基已接警",
           "已收到本船遇险报告，正在协调救援。", true);
  return bool(e.acknowledged);
}
bool Exercise::finish() {
  auto &b = current();
  if (!own() || !b.incident())
    return false;
  auto &e = b.events[b.alarm];
  e.ended = send(MessageKind::End, e.id, scenario.shore, "结束遇险演练",
                 "本轮本船遇险演练已结束。");
  if (!e.ended)
    return false;
  b.alarm.clear();
  return true;
}
void Exercise::toggleCheck(int i) {
  auto &b = current();
  if (!b.incident() || i < 0 || i >= checks.size())
    return;
  auto &done = b.events[b.alarm].done;
  if (!done.remove(i))
    done.insert(i);
}
} // namespace borelis::ship
