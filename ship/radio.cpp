#include "radio.h"
namespace borelis::ship {
namespace {
constexpr Channel priority[]{Channel::Beidou, Channel::Iridium, Channel::Vdes,
                             Channel::Base};
}
QString channelName(Channel c) {
  switch (c) {
  case Channel::Auto:
    return "自动选择";
  case Channel::Base:
    return "基站网络";
  case Channel::Beidou:
    return "北斗短报文";
  case Channel::Iridium:
    return "铱星";
  case Channel::Vdes:
    return "VDES";
  default:
    return "无可用链路";
  }
}
QString deliveryName(Delivery state) {
  switch (state) {
  case Delivery::Queued:
    return "待发送";
  case Delivery::Sent:
    return "已发出";
  case Delivery::Delivered:
    return "已送达";
  }
  return {};
}
bool LocalRadio::available(Channel c) const {
  return c == Channel::Auto
             ? down.size() < 4
             : c >= Channel::Base && c <= Channel::Vdes && !down.contains(c);
}
Channel LocalRadio::active() const {
  if (selection != Channel::Auto)
    return available(selection) ? selection : Channel::None;
  for (auto link : priority)
    if (available(link))
      return link;
  return Channel::None;
}
void LocalRadio::choose(Channel c) {
  if (c >= Channel::Auto && c <= Channel::Vdes)
    selection = c;
}
void LocalRadio::setAvailable(Channel c, bool on) {
  if (c < Channel::Base || c > Channel::Vdes)
    return;
  if (on)
    down.remove(c);
  else
    down.insert(c);
}
void LocalRadio::setAll(bool on) {
  for (auto c : priority)
    setAvailable(c, on);
}
int LocalRadio::queued() const {
  int count = 0;
  for (auto id : inFlight)
    count += find(id)->delivery == Delivery::Queued;
  return count;
}
const Message *LocalRadio::find(MessageId id) const {
  auto it = records.constFind(id);
  return it == records.cend() ? nullptr : &it.value();
}
bool LocalRadio::submit(Message msg, qint64 now) {
  if (!msg.id || records.contains(msg.id) || (msg.incoming && !online()))
    return false;
  if (msg.incoming) {
    msg.delivery = Delivery::Delivered;
    msg.via = active();
  } else {
    msg.delivery = Delivery::Queued;
    msg.via = Channel::None;
    inFlight.append(msg.id);
  }
  auto id = msg.id;
  records.insert(id, std::move(msg));
  pump(now);
  return true;
}
bool LocalRadio::delivered(MessageId id) {
  auto msg = records.find(id);
  if (msg == records.end() || msg->incoming || msg->delivery != Delivery::Sent)
    return false;
  msg->delivery = Delivery::Delivered;
  inFlight.removeOne(id);
  return true;
}
bool LocalRadio::pump(qint64 now) {
  auto channel = active();
  if (channel == Channel::None)
    return false;
  bool changed = false;
  QList<MessageId> done;
  // Preserve submission order, including the first report and revisions.
  for (auto id : std::as_const(inFlight)) {
    auto &msg = records[id];
    if (msg.delivery == Delivery::Queued) {
      msg.delivery = Delivery::Sent;
      msg.via = channel;
      msg.due = now + latency;
      changed = true;
    } else if (msg.delivery == Delivery::Sent && now >= msg.due)
      done.append(id);
  }
  for (auto id : done)
    changed |= delivered(id);
  return changed;
}
qint64 LocalRadio::nextDue() const {
  if (!online() || inFlight.isEmpty())
    return -1;
  return find(inFlight.first())->due;
}
} // namespace borelis::ship
