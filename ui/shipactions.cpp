#include "console.h"
#include "shipdeck.h"
namespace borelis {
using namespace ship;
using P = SheetPage;
using C = Command;
void ShipDeck::sample(bool on) {
  if (on == scene.sampleMode())
    return;
  try {
    if (on)
      scene.switchSample(exercise.scenario.example());
    else
      scene.switchSample(std::nullopt);
  } catch (const QString &msg) {
    map->notify(msg);
    return;
  }
  if (on) {
    if (map->isWorld())
      desk.setWorld(false);
    if (desk.focused())
      desk.focusView(false);
    map->reset();
    scene.setTargetsVisible(true);
  }
  sync();
}
bool ShipDeck::command(Command c) {
  switch (c) {
  case C::Task:
    showJob(exercise.book().task);
    break;
  case C::Checklist:
    open(lhs, P::Checklist);
    break;
  case C::Progress:
  case C::AlarmStatus:
    open(rhs, P::Progress);
    break;
  case C::Demo:
    open(rhs, rhs.page == P::Demo ? P::Closed : P::Demo);
    break;
  case C::Supplement:
    edit();
    break;
  default:
    return false;
  }
  return true;
}
void ShipDeck::simulate(int seed) {
  // Inbound traffic must not run any view command. In particular leave
  // the current tool, focus widget, camera, and selection alone.
  if (!exercise.receive(seed)) {
    auto existing =
        exercise.book().request(exercise.scenario.requests.value(seed).id);
    if (existing)
      map->notify("相同请求已记录，请在通信记录中查看");
    else if (!exercise.book().radio.online())
      map->notify("通信中断，恢复链路后可模拟来信");
    else
      map->notify("未找到本船或求援船，可按 D 载入演练样例");
    return;
  }
  card = exercise.scenario.requests.at(seed).id;
  firstRow = 0;
  if (rhs.page == P::Demo)
    setPage(rhs, P::Closed);
  refresh();
}
void ShipDeck::openLog() {
  firstRow = 0;
  card.clear();
  open(rhs, P::Log);
}
void ShipDeck::showJob(QString id) {
  auto j = exercise.book().request(id);
  if (!j)
    return;
  exercise.read(id);
  reading = id;
  reason = -1;
  if (card == id)
    card.clear();
  setPage(rhs, P::Closed);
  open(lhs, P::Job);
  if (!map->editingTool)
    fitPair(*j);
}
void ShipDeck::fitPair(const Request &j) {
  auto a = exercise.own(), b = scene.manager.find(j.target);
  if (!a || !b || !exercise.estimate(j).nauticalMiles) {
    map->notify("船位待核实，暂无法同屏定位");
    return;
  }
  if (!map->isWorld() && std::min(a->state.ll.y(), b->state.ll.y()) < rim)
    desk.setWorld(true);
  scene.setTargetsVisible(true);
  map->following.clear();
  if (!map->editingTool)
    scene.current = map->selected = j.target;
  map->fit({a->state.ll, b->state.ll}, map->isWorld() ? 24. : 8.);
  map->changed();
}
void ShipDeck::decide(bool yes) {
  if (!exercise.decide(reading, yes, reason))
    return;
  const auto &b = exercise.book();
  auto msg = b.radio.find(b.request(reading)->answer);
  closeSide(true);
  auto state = msg->delivery == Delivery::Queued
                   ? "应答待补发"
                   : "应答" + deliveryName(msg->delivery);
  map->notify(QString(yes ? "已接受" : "无法参与") + " · " + state);
}
void ShipDeck::raiseAlarm() {
  if (!exercise.own()) {
    map->notify("请先在船舶属性中设置本船");
    return;
  }
  bool first = exercise.alarm();
  if (first) {
    if (desk.focused())
      desk.focusView(false);
    if (map->isWorld() && exercise.own()->state.ll.y() >= rim)
      desk.setWorld(false);
    if (desk.focused())
      desk.focusView(false);
    if (scene.page != Page::None || map->editingTool)
      scene.collapse();
    scene.setTargetsVisible(true);
    card.clear();
    setPage(lhs, P::Closed);
    map->dismissNotice();
  }
  open(rhs, P::Progress);
}
void ShipDeck::edit() {
  auto e = exercise.book().incident();
  if (!e)
    return;
  auto latest = e->latest();
  selectedCauses = latest.causes;
  selectedNeeds = latest.needs;
  open(rhs, P::Supplement);
}
void ShipDeck::showPacket(MessageId id, P from) {
  if (!exercise.book().radio.find(id))
    return;
  packet = id;
  packetBack = from;
  packetOffset = 0;
  open(rhs, P::Packet);
}
void ShipDeck::moveLog(int amount) {
  if (rhs.page == P::Log) {
    firstRow = std::clamp(
        firstRow + amount, 0,
        std::max(0, int(exercise.book().radio.history().size()) - 5));
  } else if (rhs.page == P::Packet) {
    packetOffset =
        std::clamp(packetOffset + amount, 0, std::max(0, packetLines - 8));
  }
  update();
}
void ShipDeck::act(const QString &key) {
  const auto &book = exercise.book();
  const auto &radio = book.radio;
  auto which = [&](QString prefix) { return key.mid(prefix.size()).toInt(); };
  auto toggle = [](QStringList &set, const QStringList &list, int i) {
    if (i >= 0 && i < list.size() && !set.removeOne(list[i]))
      set.append(list[i]);
  };
  if (key == "closeLeft")
    closeSide(true);
  else if (key == "closeRight")
    closeSide(false);
  else if (key == "risk")
    open(lhs, P::Risk);
  else if (key == "self")
    open(lhs, P::Profile);
  else if (key == "locate") {
    closeSide(true);
    scene.locateOwn();
  } else if (key == "sos")
    raiseAlarm();
  else if (key == "comm" || key == "records")
    openLog();
  else if (key == "readCard")
    showJob(card);
  else if (key == "laterCard") {
    card.clear();
    refresh();
  } else if (key == "pair") {
    if (auto j = book.request(reading))
      fitPair(*j);
  } else if (key == "later")
    closeSide(true);
  else if (key == "accept")
    decide(true);
  else if (key == "deny") {
    reason = -1;
    open(lhs, P::Decline);
  } else if (key == "denyConfirm")
    decide(false);
  else if (key == "reconsider")
    open(lhs, P::Job);
  else if (key.startsWith("reason"))
    reason = which("reason");
  else if (key == "viewReply" || key == "original") {
    if (auto j = book.request(reading))
      showPacket(key == "original" ? j->original : j->answer, P::Log);
  } else if (key == "network")
    open(rhs, P::Network);
  else if (key == "demo")
    open(rhs, P::Demo);
  else if (key == "sample")
    sample(!scene.sampleMode());
  else if (key == "shore" || key == "direct") {
    int seed = key == "shore" ? 0 : 1;
    auto id = exercise.scenario.requests.at(seed).id;
    if (book.request(id))
      showJob(id);
    else
      simulate(seed);
  } else if (key == "link")
    exercise.connectAll(!radio.available(Channel::Auto));
  else if (key.startsWith("channel"))
    exercise.choose(Channel(which("channel")));
  else if (key == "toggleOne") {
    if (radio.chosen() == Channel::Auto)
      exercise.connectAll(!radio.online());
    else
      exercise.enable(radio.chosen(), !radio.online());
  } else if (key == "newer" || key == "older")
    moveLog(key == "older" ? 1 : -1);
  else if (key.startsWith("msg")) {
    auto id = key.mid(3).toULongLong();
    if (auto m = radio.find(id)) {
      if (m->kind == MessageKind::Request)
        showJob(m->correlation);
      else
        showPacket(id, P::Log);
    }
  } else if (key == "return")
    back();
  else if (key == "append")
    edit();
  else if (key.startsWith("check"))
    exercise.toggleCheck(which("check"));
  else if (key.startsWith("cause"))
    toggle(selectedCauses, causes, which("cause"));
  else if (key.startsWith("need"))
    toggle(selectedNeeds, needs, which("need"));
  else if (key == "saveEdit") {
    if (exercise.revise(selectedCauses, selectedNeeds))
      open(rhs, P::Progress);
  } else if (key == "first") {
    if (auto e = book.incident())
      showPacket(e->first, P::Progress);
  } else if (key == "latest") {
    if (auto e = book.incident())
      showPacket(e->latest().message, P::Progress);
  } else if (key == "ack") {
    if (exercise.acknowledge())
      open(rhs, P::Progress);
  } else if (key == "finish")
    open(rhs, P::End);
  else if (key == "resetDemo")
    open(rhs, P::Reset);
  else if (key == "confirm") {
    if (rhs.page == P::End) {
      if (!exercise.finish())
        return;
      map->notify("本船遇险演练已结束，记录已归档");
    } else if (rhs.page == P::Reset) {
      exercise.reset();
      map->notify("已重置本船演练");
    } else
      return;
    card.clear();
    reading.clear();
    setPage(lhs, P::Closed);
    setPage(rhs, P::Closed);
    refresh();
  }
  update();
}
} // namespace borelis
