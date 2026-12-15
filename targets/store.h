#pragma once
#include "json.h"
#include <QtSql>
namespace borelis {
struct IceVersion {
  QDate date;
  QString source, path, sha256;
  int marginal = 0, pack = 0;
};
class Store {
public:
  explicit Store(const QString &databasePath);
  ~Store();
  Q_DISABLE_COPY(Store)
  void replace(const Dataset &data, bool backup = true);
  void commit(const Packet &);
  void checkpoint(const Dataset &data);
  Dataset load() const;
  void recordIce(const IceVersion &);
  QList<IceVersion> iceVersions() const;
  QString lastBackup;
  static QString defaultPath();

private:
  QSqlDatabase db;
  QSqlQuery run(QString sql, QVariantList args = {}) const;
  void transaction(std::function<void()> fn);
  enum class Write { Full, Patch, Checkpoint };
  void insertProfiles(const Dataset &);
  void persist(const Dataset &, Write mode);
  void close();
};
} // namespace borelis
