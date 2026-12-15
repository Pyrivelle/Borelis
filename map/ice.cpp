#include "ice.h"
#include <QtNetwork>

QString iceFolder() {
  return QStandardPaths::writableLocation(
             QStandardPaths::AppLocalDataLocation) +
         "/ice";
}
MapData cachedIce(QString folder) {
  QDir dir(folder);
  for (auto file : dir.entryList({"????-??-??.zip"}, QDir::Files,
                                 QDir::Name | QDir::Reversed)) {
    auto date = QDate::fromString(file.left(10), Qt::ISODate);
    if (!date.isValid() || date > QDate::currentDate())
      continue;
    auto a = readIce(dir.filePath(file));
    if (a->error.isEmpty() && a->iceDate == date)
      return a;
  }
  return {};
}
namespace {
IceResult saveIce(QString folder, QByteArray bytes, QDate current,
                  QDate expected) {
  if (!bytes.startsWith("PK\003\004"))
    return {{}, "冰图格式异常", {}};
  if (!QDir().mkpath(folder))
    return {{}, "无法创建冰图目录", folder};
  QTemporaryFile tmp(folder + "/incoming-XXXXXX.zip");
  if (!tmp.open() || tmp.write(bytes) != bytes.size() || !tmp.flush())
    return {{}, "冰图写入失败", tmp.errorString()};
  tmp.close();
  auto a = readIce(tmp.fileName());
  if (!a->error.isEmpty())
    return {{}, "冰图校验失败", a->error};
  if (expected.isValid() && expected != a->iceDate)
    return {{}, "冰图日期不一致", {}};
  if (current.isValid() && a->iceDate <= current)
    return {{}, "暂无新版", {}};
  QSaveFile out(folder + "/" + a->iceDate.toString(Qt::ISODate) + ".zip");
  if (!out.open(QIODevice::WriteOnly) || out.write(bytes) != bytes.size() ||
      !out.commit())
    return {a, "未能保存", out.errorString()};
  return {a, a->iceDate == QDate::currentDate() ? "已更新" : "最新发布", {}};
}
} // namespace
static IceResult requestIce(QString folder, QDate current, QDate archive) {
  // This function runs on a worker. The HTTPS request also tests actual service
  // reachability.
  if (current == QDate::currentDate())
    return {{}, "本地已是今日", {}};
  QNetworkAccessManager manager;
  QString endpoint =
      archive.isValid()
          ? "https://usicecenter.gov/File/DownloadArchive?prd=5" +
                archive.toString("MMddyyyy")
          : QString("https://usicecenter.gov/File/DownloadCurrent?pId=5");
  QNetworkRequest req{QUrl(endpoint)};
  req.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                   QNetworkRequest::SameOriginRedirectPolicy);
  req.setRawHeader("User-Agent", "BorelisMap/2.0");
  req.setTransferTimeout(20000);
  QEventLoop loop;
  QTimer timer;
  timer.setSingleShot(true);
  auto reply = manager.get(req);
  QByteArray bytes;
  QString reason;
  QDate expected;
  constexpr qint64 limit = 32 * 1024 * 1024;
  reply->setReadBufferSize(256 * 1024);
  auto stop = [&](QString why) {
    reason = why;
    reply->abort();
  };
  QObject::connect(&timer, &QTimer::timeout, &loop, [&] { stop("连接超时"); });
  QObject::connect(reply, &QNetworkReply::metaDataChanged, &loop, [&] {
    if (reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() !=
        200)
      return;
    auto header = QString::fromLatin1(reply->rawHeader("Content-Disposition"));
    auto m = QRegularExpression("(nic_miz[0-9]{7}nc_pl_a)\\.zip",
                                QRegularExpression::CaseInsensitiveOption)
                 .match(header);
    expected = iceProductDate(m.captured(1));
    if (current.isValid() && expected.isValid() && expected <= current)
      stop("暂无新版");
    else if (reply->header(QNetworkRequest::ContentLengthHeader).toLongLong() >
             limit)
      stop("冰图过大");
  });
  QObject::connect(reply, &QIODevice::readyRead, &loop, [&] {
    bytes += reply->readAll();
    if (bytes.size() > limit)
      stop("冰图过大");
  });
  QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
  timer.start(60000);
  if (!reply->isFinished())
    loop.exec();
  if (!reason.isEmpty())
    return {{}, reason, {}};
  if (reply->error() != QNetworkReply::NoError ||
      reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt() != 200)
    return {{}, "网络或站点不可用", reply->errorString()};
  bytes += reply->readAll();
  if (bytes.size() > limit)
    return {{}, "冰图过大", {}};
  if (archive.isValid() && expected.isValid() && expected != archive)
    return {{}, "归档日期不匹配", {}};
  return saveIce(folder, bytes, current,
                 archive.isValid() ? archive : expected);
}
IceResult fetchIce(QString folder, QDate current) {
  return requestIce(folder, current, {});
}
IceResult iceForDate(QString folder, QDate day, bool allowNetwork) {
  if (!day.isValid() || day > QDate::currentDate())
    return {{}, "无效冰图日期", {}};
  auto file = QDir(folder).filePath(day.toString(Qt::ISODate) + ".zip");
  if (QFile::exists(file)) {
    auto data = readIce(file);
    if (data->error.isEmpty() && data->iceDate == day)
      return {data, "历史缓存", {}};
    if (!allowNetwork)
      return {{}, "本地冰图损坏或日期不符", data->error};
  }
  if (!allowNetwork)
    return {{}, "该日无本地冰图", {}};
  auto result = requestIce(folder, {}, day);
  if (result.atlas && result.status != "未能保存")
    result.status = "历史归档";
  return result;
}
void iceTests() {
  if (iceProductDate("nic_miz2024366nc_pl_a") != QDate(2024, 12, 31) ||
      iceProductDate("nic_miz2025366nc_pl_a").isValid() ||
      iceProductDate("nic_miz2026000nc_pl_a").isValid())
    throw QString("ice dates");
  QTemporaryDir d;
  if (iceForDate(d.path(), QDate(2024, 3, 1), false).atlas)
    throw QString("missing archive");
  if (!d.isValid() || cachedIce(d.path()) ||
      saveIce(d.path(), "bad", {}, {}).atlas ||
      saveIce(d.path(), "PK\003\004bad", {}, {}).atlas ||
      fetchIce(d.path(), QDate::currentDate()).status != "本地已是今日")
    throw QString("ice cache");
}
