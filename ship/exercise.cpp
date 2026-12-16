#include "exercise.h"
#include "geodesy.h"
#include "json.h"
#include <cmath>

namespace borelis::ship {
const QStringList causes{"冰困", "动力故障", "碰撞",     "搁浅",     "船体破损",
                         "进水", "火灾",     "人员伤病", "人员落水", "其他"};
const QStringList needs{"破冰协助", "拖带救援",       "医疗救助", "人员转移",
                        "燃油补给", "食品及保暖物资", "技术支持", "其他"};
const QStringList reasons{"本船航行条件受限", "不具备相应救援能力",
                          "本船存在安全风险", "正在执行其他任务", "其他原因"};
const QStringList checks{"人员清点", "防寒防护", "伤病情况",
                         "船体状态", "通信保障", "救生准备"};
const QStringList checkNotes{"在船人数、失联人员", "救生服与保暖物资",
                             "受伤人数及医疗需求", "破损、进水及设备异常",
                             "联络及备用电源状态", "救生设备与应急物资"};
namespace {
bool located(const Target *t) {
  return t && qAbs(t->state.ll.x()) <= 180. && qAbs(t->state.ll.y()) <= 90.;
}
bool moving(const Target *t) {
  return t && std::isfinite(t->state.knots) && t->state.knots > 0;
}
} // namespace
QString decisionName(Decision state) {
  switch (state) {
  case Decision::Pending:
    return "待应答";
  case Decision::Accepted:
    return "已接受";
  case Decision::Declined:
    return "无法参与";
  case Decision::Interrupted:
    return "协助中断";
  }
  return {};
}
QString choices(const QStringList &values) {
  return values.isEmpty() ? "待补充" : values.join("、");
}
QString position(const Target *t) {
  return located(t) ? positionText(t->state.ll, 2) : "待核实";
}
QString utcText(qint64 utc, bool date) {
  return QDateTime::fromMSecsSinceEpoch(utc, QTimeZone::UTC)
      .toString(date ? "yyyy-MM-dd HH:mm:ss" : "HH:mm:ss");
}
Scenario Scenario::load() {
  auto obj = QJsonDocument::fromJson(readPacket(":/ship-drill.json")).object();
  Scenario s;
  s.own = obj["ownShipId"].toString();
  s.samplePatch = QJsonDocument(obj["snapshotPatch"].toObject())
                      .toJson(QJsonDocument::Compact);
  s.shore = obj["shoreStation"].toString();
  s.notice = obj["notice"].toString();
  auto risk = obj["risk"].toObject();
  s.levelName = risk["name"].toString();
  s.level = risk["level"].toInt();
  s.summary = risk["summary"].toString();
  for (auto v : risk["scores"].toArray())
    s.scores.append(v.toInt());
  for (auto v : obj["requests"].toArray()) {
    auto r = v.toObject();
    s.requests.append({r["id"].toString(), r["target"].toString(),
                       r["cause"].toString(), r["assistance"].toString(),
                       r["source"].toString() == "shore"});
  }
  if (s.own.isEmpty() || s.shore.isEmpty() || s.scores.size() != 4 ||
      s.requests.size() != 2 || s.requests[0].id == s.requests[1].id)
    throw QString("内置演练样例格式错误");
  return s;
}
Dataset Scenario::example() const {
  auto base = decodePacket(readPacket(":/targets.json")).data;
  auto data = decodePacket(samplePatch, base).data;
  if (!data.objects.contains(own) || data.objects.value(own).kind != Kind::Ship)
    throw QString("演练样例缺少本船");
  data.initialOwn = own;
  for (auto &t : data.objects)
    if (!t.fixed())
      t.track = {{data.utcMs, t.state.ll}};
  return data;
}
QString Estimate::distance() const {
  return nauticalMiles ? QString::number(*nauticalMiles, 'f', 1) + " 海里"
                       : "待核实";
}
QString Estimate::duration() const {
  return minutes
             ? QString("%1 小时 %2 分").arg(*minutes / 60).arg(*minutes % 60)
             : "待核实";
}
int Book::unread() const {
  int n = 0;
  for (auto &j : requests)
    n += j.pending() && !j.read();
  return n;
}
int Book::pending() const {
  int n = 0;
  for (auto &j : requests)
    n += j.pending();
  return n;
}
const Request *Book::request(const QString &id) const {
  auto it = requests.constFind(id);
  return it == requests.cend() ? nullptr : &it.value();
}
const Incident *Book::incident() const {
  auto it = events.constFind(alarm);
  return it == events.cend() ? nullptr : &it.value();
}
QString Book::progress() const {
  auto e = incident();
  if (!e)
    return "遇险报警";
  if (e->acknowledged)
    return "岸基已接警";
  auto state = radio.find(e->first)->delivery;
  return state == Delivery::Delivered ? "等待接警"
                                      : "首报" + deliveryName(state);
}
QList<MessageId> Book::timeline() const {
  QList<MessageId> pinned, normal;
  auto it = radio.history().cend();
  while (it != radio.history().cbegin()) {
    --it;
    auto r = request(it->correlation);
    (it->kind == MessageKind::Request && r && r->pending() ? pinned : normal)
        .append(it.key());
  }
  // Preserve reverse arrival order for messages created on the same tick
  // while the navigation clock is paused.
  for (auto rows : {&pinned, &normal})
    std::stable_sort(rows->begin(), rows->end(),
                     [this](MessageId a, MessageId b) {
                       return radio.find(a)->utc > radio.find(b)->utc;
                     });
  pinned.append(normal);
  return pinned;
}

Exercise::Exercise(const TargetManager &m, const Viewer &v)
    : scenario(Scenario::load()), manager(m), viewer(v) {
  elapsed.start();
  timer.setSingleShot(true);
  timer.setTimerType(Qt::PreciseTimer);
  connect(&timer, &QTimer::timeout, this, [this] { pump(); });
  switchOwner(false);
}
const Target *Exercise::own() const {
  auto t = manager.find(viewer.ownShip);
  return t && t->kind == Kind::Ship ? t : nullptr;
}
const Target *Exercise::counterpart(int seed) const {
  if (seed < 0 || seed >= scenario.requests.size())
    return nullptr;
  auto t = manager.find(scenario.requests.at(seed).target);
  return t && t->kind == Kind::Ship && t != own() ? t : nullptr;
}
const Book &Exercise::book() const { return books.constFind(key).value(); }
Book &Exercise::current() { return books[key]; }
bool Exercise::switchOwner(bool example) {
  auto id = (example ? QString("demo/") : QString("live/")) + viewer.ownShip;
  if (key == id)
    return false;
  key = id;
  sample = example;
  if (!books.contains(key))
    reset();
  return true;
}
void Exercise::reset() {
  current() = Book{};
  if (sample && own() && !scenario.notice.isEmpty())
    send(MessageKind::Notice, {}, scenario.shore, "航行通告", scenario.notice,
         true);
  schedule();
}
void Exercise::schedule() {
  qint64 due = -1;
  for (auto &b : std::as_const(books)) {
    auto next = b.radio.nextDue();
    if (next >= 0 && (due < 0 || next < due))
      due = next;
  }
  if (due < 0)
    timer.stop();
  else
    timer.start(int(std::max<qint64>(1, due - elapsed.elapsed())));
}
void Exercise::pump() {
  bool changed = false;
  auto now = elapsed.elapsed();
  for (auto it = books.begin(); it != books.end(); ++it)
    if (it->radio.pump(now) && it.key() == key)
      changed = true;
  schedule();
  if (changed && onDelivery)
    onDelivery();
}
void Exercise::choose(Channel c) {
  current().radio.choose(c);
  pump();
}
void Exercise::enable(Channel c, bool on) {
  current().radio.setAvailable(c, on);
  pump();
}
void Exercise::connectAll(bool on) {
  current().radio.setAll(on);
  pump();
}
MessageId Exercise::send(MessageKind kind, const QString &correlation,
                         const QString &party, QString title, QString body,
                         bool incoming) {
  auto self = own();
  if (!self)
    return 0;
  Message m;
  m.id = ++sequence;
  m.owner = self->id;
  m.correlation = correlation;
  m.kind = kind;
  m.utc = manager.snapshot().utcMs;
  m.incoming = incoming;
  m.sender = incoming ? party : self->name;
  m.recipient = incoming ? self->name : party;
  m.title = std::move(title);
  m.body = std::move(body);
  if (!current().radio.submit(std::move(m), elapsed.elapsed()))
    return 0;
  schedule();
  return sequence;
}
bool Exercise::receive(int seed) {
  auto t = counterpart(seed);
  if (!own() || !t || !book().radio.online())
    return false;
  const auto &s = scenario.requests.at(seed);
  if (book().request(s.id))
    return false;
  Request j;
  j.id = s.id;
  j.shore = s.shore;
  j.from = s.shore ? scenario.shore : t->name;
  j.target = t->id;
  j.name = t->name;
  j.cause = s.cause;
  j.help = s.help;
  auto title = (s.shore ? "救援请求 · " : "他船求援 · ") + j.name;
  auto body = j.name + "发生" + j.cause + "，请求" + j.help + "。\n来信船位  " +
              position(t);
  j.original = send(MessageKind::Request, j.id, j.from, title, body, true);
  if (!j.original)
    return false;
  current().requests.insert(s.id, j);
  return true;
}
bool Exercise::read(const QString &id) {
  auto it = current().requests.find(id);
  if (!own() || it == current().requests.end() || it->read())
    return false;
  it->receipt = send(MessageKind::ReadReceipt, id, it->from,
                     "已阅 · " + it->name, "已查看救援请求，尚未作出决定。");
  return it->read();
}
Estimate Exercise::estimate(const Request &j) const {
  auto a = own(), b = manager.find(j.target);
  Estimate value;
  if (!located(a) || !located(b))
    return value;
  double nm = distanceKm(a->state.ll, b->state.ll) / 1.852;
  if (!std::isfinite(nm))
    return value;
  value.nauticalMiles = nm;
  if (moving(a)) {
    auto min = 60. * nm / a->state.knots;
    if (min < std::numeric_limits<int>::max())
      value.minutes = qRound(min);
  }
  return value;
}
bool Exercise::decide(const QString &id, bool accept, int reason) {
  auto &b = current();
  auto it = b.requests.find(id);
  if (!own() || it == b.requests.end() || !it->pending() || !it->read())
    return false;
  if (accept && (!b.task.isEmpty() || b.incident()))
    return false;
  if (!accept && (reason < 0 || reason >= reasons.size()))
    return false;
  auto &j = it.value();
  auto decision = accept ? Decision::Accepted : Decision::Declined;
  auto body = accept ? "本船确认参与对" + j.name + "的救援。\n预计航时  " +
                           estimate(j).duration() +
                           "\n按当前航速和直线距离估算，未计冰况。"
                     : "本船无法参与对" + j.name + "的救援。\n原因  " +
                           reasons.at(reason);
  j.answer = send(MessageKind::Answer, id, j.from,
                  decisionName(decision) + " · " + j.name, body);
  if (!j.answer)
    return false;
  j.decision = decision;
  if (accept)
    b.task = id;
  else
    j.reason = reasons.at(reason);
  return true;
}
} // namespace borelis::ship
