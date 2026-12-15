#include "xlsx.h"
#include <cpl_vsi.h>
namespace borelis {
namespace {
class Workbook {
  QString root;
  QMap<QString, QString> files;
  QStringList strings;
  QByteArray part(QString name, bool optional = false) const {
    auto path = (root + name).toUtf8();
    VSIStatBufL st{};
    if (VSIStatL(path, &st) != 0 && optional)
      return {};
    if (st.st_size < 1 || st.st_size > 33554432)
      throw QString("工作簿组件缺失或过大 ") + name;
    auto f = VSIFOpenL(path, "rb");
    if (!f)
      throw QString("无法读取 ") + name;
    QByteArray buf(st.st_size, Qt::Uninitialized);
    auto n = VSIFReadL(buf.data(), 1, buf.size(), f);
    VSIFCloseL(f);
    if (qsizetype(n) != buf.size())
      throw QString("文件不完整 ") + name;
    return buf;
  }
  template <class Visit>
  void scan(QString name, Visit visit, bool optional = false) const {
    auto bytes = part(name, optional);
    if (bytes.isEmpty())
      return;
    QXmlStreamReader xml(bytes);
    while (!xml.atEnd()) {
      auto token = xml.readNext();
      if (token == QXmlStreamReader::DTD)
        throw QString("不支持带 DTD 的工作簿");
      if (token == QXmlStreamReader::StartElement)
        visit(xml);
    }
    if (xml.hasError())
      throw QString("工作簿结构错误 ") + name + " " + xml.errorString();
  }

public:
  bool dates1904 = false;
  explicit Workbook(QString path) {
    root = "/vsizip/{" + QFileInfo(path).absoluteFilePath() + "}/";
    QMap<QString, QString> targets;
    scan("xl/_rels/workbook.xml.rels", [&](QXmlStreamReader &x) {
      if (x.name() != u"Relationship")
        return;
      auto attrs = x.attributes();
      auto name = attrs.value("Target").toString();
      if (name.startsWith('/'))
        name.remove(0, 1);
      else
        name.prepend("xl/");
      if (name.startsWith("xl/worksheets/") && !name.contains("..") &&
          !name.contains('\\'))
        targets.insert(attrs.value("Id").toString(), name);
    });
    scan("xl/workbook.xml", [&](QXmlStreamReader &x) {
      auto attrs = x.attributes();
      if (x.name() == u"workbookPr")
        dates1904 = attrs.value("date1904") == u"1" ||
                    attrs.value("date1904") == u"true";
      if (x.name() == u"sheet") {
        for (auto a : attrs)
          if (a.name() == u"id" && targets.contains(a.value().toString()))
            files.insert(attrs.value("name").toString(),
                         targets.value(a.value().toString()));
      }
    });
    scan(
        "xl/sharedStrings.xml",
        [&](QXmlStreamReader &x) {
          if (x.name() == u"si")
            strings << x.readElementText(
                QXmlStreamReader::IncludeChildElements);
        },
        true);
  }
  Rows read(QString sheet) const {
    if (!files.contains(sheet))
      throw QString("缺少工作表 ") + sheet;
    Rows rows;
    scan(files.value(sheet), [&](QXmlStreamReader &x) {
      if (x.name() != u"c")
        return;
      auto ref = x.attributes().value("r").toString();
      auto type = x.attributes().value("t").toString();
      int i = 0, col = 0;
      while (i < ref.size() && ref[i].isLetter()) {
        col = col * 26 + (ref[i].unicode() - 'A' + 1);
        ++i;
      }
      int row = ref.mid(i).toInt();
      if (row < 5 || col < 2) {
        x.skipCurrentElement();
        return;
      }
      QString value;
      auto address = sheet + "!" + ref;
      while (x.readNextStartElement()) {
        if (x.name() == u"f")
          throw address + " 含公式，请先粘贴为值";
        if (x.name() == u"v" || x.name() == u"is")
          value = x.readElementText(QXmlStreamReader::IncludeChildElements);
        else
          x.skipCurrentElement();
      }
      if (type == "e")
        throw address + " 是 Excel 错误值";
      if (type == "s") {
        bool ok;
        int index = value.toInt(&ok);
        if (!ok || index < 0 || index >= strings.size())
          throw address + " 文本索引无效";
        value = strings[index];
      }
      value = value.trimmed();
      if (value.isEmpty())
        return;
      if (row > 100005 || col > 32 || value.size() > 1024)
        throw address + " 超出模板范围";
      auto &record = rows[row];
      while (record.size() < col - 1)
        record.append(QString());
      record[col - 2] = value;
    });
    return rows;
  }
};
const QMap<QString, QString> headers{
    {"Vessel",
     "船舶ID 船名 MMSI 船型 人员数 主要设备 通信设备 受管理 默认本船"},
    {"VesselState", "船舶ID 经度 纬度 航速(kn) 航向(°) 航行状态 通信状态 "
                    "遇险时间(UTC) 险情 风险因素"},
    {"RescueStation",
     "站点ID 站点名称 类型 经度 纬度 管辖区域 联系方式 保障能力"},
    {"RescueResource", "资源ID 类型 关联船舶ID 所属站点ID 航空器名称 经度 纬度 "
                       "速度(kn) 航向(°) 任务状态"},
    {"RescueCapability", "资源ID 破冰厚度(m) 航程(km) 可接收人数 救援能力"}};
struct Record {
  QString sheet;
  int row;
  const QStringList &cells;
  [[noreturn]] void fail(int col, QString why) const {
    throw QString("%1!%2%3（%4）%5")
        .arg(sheet)
        .arg(QChar('B' + col))
        .arg(row)
        .arg(headers[sheet].split(' ').value(col), why);
  }
  QString operator[](int col) const { return cells.value(col); }
  QString required(int col) const {
    auto v = cells.value(col);
    if (v.isEmpty())
      fail(col, "不能为空");
    return v;
  }
  QString id(int col) const {
    auto v = required(col).toUpper();
    static const QRegularExpression re("^[A-Z0-9][A-Z0-9_.-]{0,63}$");
    if (!re.match(v).hasMatch())
      fail(col, "请使用字母、数字、点、横线或下划线");
    return v;
  }
  double number(int col, double lo, double hi) const {
    bool ok;
    auto n = required(col).toDouble(&ok);
    if (!ok || !std::isfinite(n) || n < lo || n > hi)
      fail(col, QString("请填 %1 到 %2 之间的数值").arg(lo).arg(hi));
    return n;
  }
  int count(int col) const {
    auto n = number(col, 0, 1000000);
    if (int(n) != n)
      fail(col, "请填整数");
    return int(n);
  }
  bool flag(int col) const {
    auto v = required(col);
    if (v != "是" && v != "否")
      fail(col, "请填是或否");
    return v == "是";
  }
  QPointF point(int i) const {
    return {number(i, -180, 180), number(i + 1, -90, 90)};
  }
  void motion(Motion &s, int i) const {
    s.ll = point(i);
    s.knots = number(i + 2, 0, 2000);
    s.heading = number(i + 3, 0, 360);
    if (s.heading >= 360)
      fail(i + 3, "航向必须小于 360°");
  }
  QDateTime time(int i, bool dates1904) const {
    auto text = required(i);
    bool ok;
    double n = text.toDouble(&ok);
    if (ok && n >= 0 && n < 2958466) {
      auto epoch = dates1904 ? QDate(1904, 1, 1) : QDate(1899, 12, 30);
      return QDateTime(epoch, QTime(0, 0), QTimeZone::UTC)
          .addSecs(qRound64(n * 86400));
    }
    auto stamp = QDateTime::fromString(text, Qt::ISODate);
    if (!stamp.isValid())
      fail(i, "请填有效的 UTC 日期时间");
    if (stamp.timeSpec() == Qt::LocalTime)
      stamp.setTimeZone(QTimeZone::UTC);
    return stamp.toUTC();
  }
};
} // namespace
Sheets readWorkbook(const QString &file) {
  QFile input(file);
  if (!input.open(QIODevice::ReadOnly) || input.size() > 32 * 1024 * 1024 ||
      input.peek(2) != "PK")
    throw QString("无法读取 .xlsx 工作簿 ") + file;
  // Work on one stable copy, including when the input is a Qt resource.
  QTemporaryFile tmp(QDir::tempPath() + "/borelis-XXXXXX.xlsx");
  if (!tmp.open() || tmp.write(input.readAll()) != input.size() || !tmp.flush())
    throw QString("临时目录无法写入");
  tmp.close();
  Workbook book(tmp.fileName());
  Sheets sheets;
  for (const auto &name : headers.keys())
    sheets.insert(name, book.read(name));
  sheets.dates1904 = book.dates1904;
  return sheets;
}
Dataset importWorkbook(const QString &file) {
  return validateWorkbook(readWorkbook(file));
}
Dataset validateWorkbook(const Sheets &sheets) {
  Dataset d;
  d.utcMs = QDateTime::currentMSecsSinceEpoch();
  QSet<QString> ids, mmsis, states, capabilities;
  QMap<QString, QString> resources;
  auto read = [&](QString name, auto fn) {
    auto table = sheets.value(name);
    auto fields = headers[name].split(' ');
    if (table.take(5) != fields)
      throw name + " 第 5 行列名或顺序不匹配，请使用配套模板";
    for (auto it = table.cbegin(); it != table.cend(); ++it) {
      if (it.value().size() > fields.size())
        throw QString("%1 第 %2 行有多余字段").arg(name).arg(it.key());
      Record r{name, it.key(), it.value()};
      fn(r);
    }
  };
  auto newId = [&](const Record &r) {
    auto id = r.id(0);
    if (ids.contains(id))
      r.fail(0, "ID 重复 " + id);
    ids.insert(id);
    return id;
  };
  read("Vessel", [&](const Record &r) {
    auto id = newId(r);
    auto &t = d.objects[id];
    t.id = id;
    t.name = r.required(1);
    t.mmsi = r.required(2);
    if (!QRegularExpression("^[0-9]{9}$").match(t.mmsi).hasMatch() ||
        mmsis.contains(t.mmsi))
      r.fail(2, "请填不重复的九位 MMSI");
    mmsis.insert(t.mmsi);
    t.shipClass = r.required(3);
    t.crew = r.count(4);
    t.equipment = r[5];
    t.communications = r[6];
    t.managed = r.flag(7);
    if (r.flag(8)) {
      if (!d.initialOwn.isEmpty())
        r.fail(8, "只能设置一艘默认本船");
      d.initialOwn = id;
    }
  });
  read("VesselState", [&](const Record &r) {
    auto id = r.id(0);
    if (!d.objects.contains(id) || states.contains(id))
      r.fail(0, "船舶不存在或状态重复 " + id);
    states.insert(id);
    auto &t = d.objects[id];
    auto &s = t.state;
    r.motion(s, 1);
    s.navigation = r.required(5);
    s.link = r.required(6);
    if (!r[7].isEmpty() || !r[8].isEmpty() || !r[9].isEmpty()) {
      s.distressUtc = r.time(7, sheets.dates1904);
      s.emergency = r.required(8);
      s.risks = r.required(9);
    }
  });
  for (const auto &t : std::as_const(d.objects))
    if (!states.contains(t.id))
      throw "VesselState 缺少船舶 " + t.id;
  read("RescueStation", [&](const Record &r) {
    auto id = newId(r);
    auto &t = d.objects[id];
    t.id = id;
    t.name = r.required(1);
    if (r[2] == "搜救中心")
      t.kind = Kind::Center;
    else if (r[2] == "救援基地")
      t.kind = Kind::Base;
    else
      r.fail(2, "应为搜救中心或救援基地");
    t.state.ll = r.point(3);
    t.jurisdiction = r[5];
    t.contact = r[6];
    t.support = r[7];
  });
  read("RescueResource", [&](const Record &r) {
    auto id = newId(r);
    auto station = r.id(3);
    if (!d.objects.contains(station) || !d.objects[station].fixed())
      r.fail(3, "站点不存在 " + station);
    QString objectId = id;
    if (r[1] == "船舶") {
      objectId = r.id(2);
      if (!states.contains(objectId) || d.objects[objectId].resource())
        r.fail(2, "未找到船舶或已关联其他资源");
      for (int i = 4; i <= 8; ++i)
        if (!r[i].isEmpty())
          r.fail(i, "船舶信息从船舶表读取，请留空");
    } else {
      if (!r[2].isEmpty())
        r.fail(2, "航空器无需关联船舶");
      auto &t = d.objects[id];
      t.id = id;
      if (r[1] == "固定翼")
        t.kind = Kind::Plane;
      else if (r[1] == "直升机")
        t.kind = Kind::Helicopter;
      else
        r.fail(1, "类型应为船舶、固定翼或直升机");
      t.name = r.required(4);
      r.motion(t.state, 5);
    }
    auto &c = d.objects[objectId].rescue;
    c.resourceId = id;
    c.stationId = station;
    c.task = r.required(9);
    resources[id] = objectId;
  });
  read("RescueCapability", [&](const Record &r) {
    auto id = r.id(0);
    if (!resources.contains(id) || capabilities.contains(id))
      r.fail(0, "资源未登记或能力重复 " + id);
    capabilities.insert(id);
    auto &t = d.objects[resources[id]];
    auto &c = t.rescue;
    if (!t.aircraft())
      c.iceMeters = r.number(1, 0, 100);
    else if (!r[1].isEmpty())
      r.fail(1, "航空器破冰厚度请留空");
    c.rangeKm = r.number(2, 0, 1000000);
    c.capacity = r.count(3);
    c.services = r.required(4);
  });
  for (auto id : resources.keys())
    if (!capabilities.contains(id))
      throw "RescueCapability 缺少资源 " + id;
  if (d.objects.isEmpty())
    throw QString("工作簿没有可加载的目标");
  for (auto &t : d.objects) {
    t.updatedMs = d.utcMs;
    if (!t.fixed())
      t.track.append({d.utcMs, t.state.ll});
  }
  return d;
}
} // namespace borelis
