#pragma once
#include "model.h"
#include "radio.h"
#include <optional>

namespace borelis::ship {
enum class Decision { Pending, Accepted, Declined, Interrupted };
QString decisionName(Decision);
extern const QStringList causes, needs, reasons, checks, checkNotes;
QString choices(const QStringList &);
QString utcText(qint64 utc, bool date = false);
QString position(const Target *);
struct RequestSeed {
  QString id, target, cause, help;
  bool shore = false;
};
struct Scenario {
  QString own, shore, notice, levelName, summary;
  int level = 0;
  QList<int> scores;
  QList<RequestSeed> requests;
  QByteArray samplePatch;
  static Scenario load();
  Dataset example() const;
};
struct Estimate {
  std::optional<double> nauticalMiles;
  std::optional<int> minutes;
  QString distance() const;
  QString duration() const;
};
struct Request {
  QString id, from, target, name, cause, help;
  bool shore = false;
  Decision decision = Decision::Pending;
  QString reason;
  MessageId original = 0, receipt = 0, answer = 0, interruption = 0;
  bool read() const { return receipt != 0; }
  bool pending() const { return decision == Decision::Pending; }
};
struct Revision {
  MessageId message = 0;
  QStringList causes, needs;
};
// Preserve the original values separately from the formatted radio text.
struct FirstReport {
  QString owner, name, mmsi;
  qint64 utc = 0;
  std::optional<QPointF> ll;
  std::optional<double> knots;
  std::optional<int> crew;
  static FirstReport capture(const Target &, qint64);
  QString body() const;
};
struct Incident {
  QString id;
  FirstReport snapshot;
  MessageId first = 0, acknowledged = 0, ended = 0;
  QList<Revision> revisions;
  QSet<int> done;
  Revision latest() const {
    return revisions.isEmpty() ? Revision{first, {}, {}} : revisions.last();
  }
};
struct Book {
  LocalRadio radio;
  QMap<QString, Request> requests;
  QMap<QString, Incident> events;
  QString task, alarm;
  int unread() const;
  int pending() const;
  const Request *request(const QString &id) const;
  const Incident *incident() const;
  QString progress() const;
  QList<MessageId> timeline() const;
};

// All ship-specific exercise data is transient. No mutating access to the
// target snapshot or SQLite connection is needed to respond or raise an alarm.
class Exercise final : public QObject {
public:
  explicit Exercise(const TargetManager &, const Viewer &);
  const Scenario scenario;
  const Target *own() const;
  const Target *counterpart(int seed) const;
  const Book &book() const;
  bool switchOwner(bool sample);
  void reset();
  void choose(Channel);
  void enable(Channel, bool);
  void connectAll(bool);
  bool receive(int seed);
  bool read(const QString &id);
  Estimate estimate(const Request &) const;
  bool decide(const QString &id, bool accept, int reason = -1);
  bool alarm();
  bool revise(QStringList selected, QStringList requested);
  bool acknowledge();
  bool finish();
  void toggleCheck(int);
  std::function<void()> onDelivery;

private:
  const TargetManager &manager;
  const Viewer &viewer;
  QMap<QString, Book> books;
  QString key;
  bool sample = false;
  quint64 sequence = 0;
  QElapsedTimer elapsed;
  QTimer timer;
  Book &current();
  MessageId send(MessageKind, const QString &correlation, const QString &party,
                 QString title, QString body, bool incoming = false);
  void pump();
  void schedule();
};
} // namespace borelis::ship
