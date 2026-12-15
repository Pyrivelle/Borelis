#pragma once
#include "model.h"
namespace borelis {
struct Packet {
  Dataset data;
  bool snapshot = false;
  QStringList changed;
  // These updates can bypass the static profile tables entirely.
  QSet<QString> stateOnly;
};
Packet decodePacket(const QByteArray &utf8, const Dataset &current = {});
QByteArray encodeSnapshot(const Dataset &);
QByteArray readPacket(const QString &path);
} // namespace borelis
