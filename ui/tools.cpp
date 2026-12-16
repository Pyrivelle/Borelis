#include "dialog.h"
#include "geodesy.h"
#include "situation.h"
#include <QtConcurrent>

namespace borelis {
namespace {
QString km(double n) { return QString::number(n, 'f', 2) + " km"; }
QString km2(double n) {
  return QLocale(QLocale::English).toString(n, 'f', 2) + " km²";
}
} // namespace
void Situation::beginTool(Tool mode, QString origin) {
  resetMode();
  map->following.clear();
  map->selected.clear();
  current.clear();
  map->tool = mode;
  map->editingTool = editing = true;
  if (mode == Tool::Ice || mode == Tool::Coordinates) {
    page = Page::None;
    panel->hide();
    if (closed)
      closed();
    updatePrompt();
    map->setFocus();
    return;
  }
  page = mode == Tool::Box     ? Page::Area
         : mode == Tool::Route ? Page::Route
                               : Page::Measure;
  panel->start(mode == Tool::Box     ? "范围冰情统计"
               : mode == Tool::Route ? "航线冰情分析"
                                     : "目标测距",
               "地图取点   /   WGS 84");
  panel->note(
      mode == Tool::Box
          ? "在地图上选择一对对角点。范围沿经纬线闭合，可跨越 180° 经线。"
          : "单击地图或目标图标添加位置。拖动平移，滚轮缩放。");
  panel->row("已选点数", "0", "points");
  panel->row("最近一点", "—", "last");
  if (mode == Tool::Route) {
    panel->action("完成航线并分析", [this] { finishTool(); }, true);
  }
  panel->actions(
      "撤销一点",
      [this] {
        if (!map->points.isEmpty())
          map->points.removeLast();
        if (map->points.isEmpty())
          measuredFrom.clear();
        panel->value("points", QString::number(map->points.size()));
        panel->value("last", map->points.isEmpty()
                                 ? "—"
                                 : positionText(map->points.last(), 3));
        updatePrompt();
      },
      "取消", [this] { cancelTool(); });
  if (auto t = manager.find(origin)) {
    map->selected = t->id;
    pointAdded(t->state.ll, t->id);
  }
  updatePrompt();
  map->setFocus();
}
void Situation::cancelTool() { clearSelection(); }
void Situation::pointAdded(QPointF p, QString id) {
  if (!editing)
    return;
  if (map->points.size() >= 256) {
    showError("每次最多选择 256 个航点。");
    return;
  }
  if (!map->points.isEmpty() && distanceKm(map->points.constLast(), p) < 1.e-6)
    return;
  if (map->points.isEmpty())
    measuredFrom = id;
  else
    measuredTo = id;
  map->points << p;
  panel->value("points", QString::number(map->points.size()));
  panel->value("last", positionText(p, 3));
  if (map->tool != Tool::Route && map->points.size() == 2)
    finishTool();
  else
    updatePrompt();
}
void Situation::finishTool() {
  if (!editing || map->points.size() < 2)
    return;
  if (map->tool == Tool::Box) {
    auto d = map->points.first() - map->points.last();
    if (std::abs(std::remainder(d.x(), 360.)) < 1e-8 ||
        std::abs(d.y()) < 1e-8) {
      map->points.removeLast();
      panel->value("points", "1");
      panel->value("last", positionText(map->points.first(), 3));
      showError("范围的经度和纬度跨度都需要大于零。");
      return;
    }
  }
  map->editingTool = editing = false;
  updatePrompt();
  if (page == Page::Area)
    renderArea();
  else if (page == Page::Route)
    renderRoute();
  else
    renderMeasure();
}
void Situation::renderMeasure() {
  if (map->points.size() != 2)
    return;
  auto a = map->points.first(), b = map->points.last();
  double bearing, dist = distanceKm(a, b, &bearing);
  panel->start("测距结果", "取点时刻的地理位置");
  if (auto t = manager.find(measuredFrom))
    panel->row("起点目标", t->name);
  panel->row("起点", positionText(a, 3));
  if (auto t = manager.find(measuredTo))
    panel->row("终点目标", t->name);
  panel->row("终点", positionText(b, 3));
  panel->section("WGS 84 测地线");
  panel->row("距离", km(dist), "distance");
  panel->row("海里", QString::number(dist / 1.852, 'f', 2) + " n mile");
  panel->row("初始方位", headingText(bearing));
  panel->action(
      "分析此段冰情",
      [this] {
        page = Page::Route;
        map->tool = Tool::Route;
        renderRoute();
      },
      true);
  panel->actions(
      "重新测量", [this] { beginTool(Tool::Measure); }, "清除",
      [this] { cancelTool(); });
}
void Situation::renderArea() {
  if (map->points.size() != 2)
    return;
  auto a = map->points.first(), b = map->points.last();
  auto south = std::min(a.y(), b.y()), north = std::max(a.y(), b.y());
  if (std::remainder(b.x() - a.x(), 360.) < 0)
    std::swap(a, b);
  auto ice = map->iceData();
  panel->start("范围冰情统计",
               a.x() > b.x() ? "跨日期变更线的经纬度范围" : "经纬度矩形");
  panel->row("西南角", positionText({a.x(), south}, 3));
  panel->row("东北角", positionText({b.x(), north}, 3));
  if (ice && ice->regions) {
    auto info = ice->regions->distribution(a.x(), south, b.x(), north);
    panel->section("USNIC   " + map->iceSummary());
    panel->row("范围总面积", km2(info.totalKm2), "area");
    panel->row("冰区要素", QString::number(info.parts));
    panel->row("边缘冰区", km2(info.marginalKm2), "marginal");
    panel->row("密集冰区", km2(info.packKm2), "pack");
    if (info.totalKm2 > 0)
      panel->row("冰区面占比",
                 QString::number(100 * (info.packKm2 + info.marginalKm2) /
                                     info.totalKm2,
                                 'f', 2) +
                     "%");
    panel->note(
        "分母为整个经纬度范围，包含陆地。冰区面占比不等同于海冰密集度。");
  } else
    panel->note("暂无冰图，加载后自动更新。");
  panel->actions(
      "重选范围", [this] { beginTool(Tool::Box); }, "清除",
      [this] { cancelTool(); });
  panel->action("查看其他日期", [this] {
    if (selectDate)
      selectDate();
  });
}
void Situation::renderRoute() {
  if (map->points.size() < 2)
    return;
  map->routeParts.clear();
  map->redrawSymbols();
  auto ice = map->iceData();
  panel->start(
      "航线冰情分析",
      QString("%1 个航点   /   WGS 84 测地线").arg(map->points.size()));
  double length = 0;
  for (int i = 1; i < map->points.size(); ++i)
    length += distanceKm(map->points[i - 1], map->points[i]);
  panel->row("总长", km(length), "length");
  if (ice && ice->regions) {
    panel->section("USNIC   " + map->iceSummary());
    panel->row("经过冰区", "计算中…", "crosses");
    panel->row("边缘冰区", "—", "marginal");
    panel->row("密集冰区", "—", "pack");
    panel->row("冰区面外", "—", "rest");
    panel->tint("marginal", map->routeColor(Zone::Marginal));
    panel->tint("pack", map->routeColor(Zone::Pack));
    panel->tint("rest", map->routeColor(Zone::Outside));
    auto n = ++environmentSerial;
    auto w = new QFutureWatcher<RouteResult>(this);
    connect(w, &QFutureWatcher<RouteResult>::finished, this, [=] {
      auto r = w->result();
      w->deleteLater();
      if (n != environmentSerial)
        return;
      panel->value("crosses", r.crossesIce() ? "是" : "未穿越已知冰区");
      panel->value("marginal", km(r.marginalKm));
      panel->value("pack", km(r.packKm));
      panel->value("rest",
                   km(std::max(0., r.totalKm - r.marginalKm - r.packKm)));
      map->routeParts = std::move(r.parts);
      map->redrawSymbols();
    });
    auto path = map->points;
    w->setFuture(QtConcurrent::run(
        [ice, path] { return ice->regions->route(path, true); }));
  } else
    panel->note("暂无冰图，加载后自动更新。");
  panel->note(
      "按选定航点间的测地线统计。未绕开陆地，冰区面外也可能存在未记录的冰。");
  panel->actions(
      "重新绘制", [this] { beginTool(Tool::Route); }, "清除",
      [this] { cancelTool(); });
  panel->action("查看其他日期", [this] {
    if (selectDate)
      selectDate();
  });
  panel->section("航点");
  int i = 0;
  for (auto p : std::as_const(map->points))
    panel->row(QString::number(++i), positionText(p, 3));
}
void Situation::coordinateDialog() {
  ConsoleDialog d(host);
  d.setWindowTitle("按经纬度查询");
  auto content = new QFormLayout(&d);
  auto box = [&](QString name, double max, double value) {
    auto spin = new QDoubleSpinBox;
    spin->setRange(-max, max);
    spin->setDecimals(6);
    spin->setSingleStep(.1);
    spin->setValue(value);
    spin->setSuffix(" °");
    spin->setMinimumWidth(182);
    content->addRow(name, spin);
    return spin;
  };
  QPointF pos = point.value_or(QPointF(-169.6, 66.6));
  if (auto t = manager.find(current))
    pos = t->state.ll;
  auto lon = box("经度（东正西负）", 180, pos.x()),
       lat = box("纬度（北正南负）", 90, pos.y());
  auto ok = d.button("查询并定位");
  content->addWidget(ok);
  connect(ok, &QPushButton::clicked, &d, &QDialog::accept);
  if (d.exec() == QDialog::Accepted) {
    QPointF pt(lon->value(), lat->value());
    inspectPoint(pt);
    changePosition(pt, 5);
  }
}
void Situation::toggleTrail(QString id) {
  if (map->trails.contains(id))
    map->trails.remove(id);
  else
    map->trails.insert(id);
  if (page == Page::Detail)
    inspectTarget();
  map->redrawSymbols();
}
void Situation::follow(QString id) {
  if (map->following == id)
    map->following.clear();
  else if (auto t = manager.find(id); t && !t->fixed()) {
    map->following = t->id;
    changePosition(t->state.ll,
                   std::max(map->camera().zoom, map->isWorld() ? 32. : 7.));
  }
  updatePrompt();
  if (page == Page::Detail)
    inspectTarget();
}
void Situation::toggleParticipant(QString id) {
  if (map->scenario.contains(id))
    map->scenario.remove(id);
  else
    map->scenario.insert(id);
  if (rowsChanged)
    rowsChanged({id}, false);
  updateControls();
  map->redrawSymbols();
  if (page == Page::Detail)
    inspectTarget();
}
void Situation::setOwn(QString id) {
  auto t = manager.find(id);
  if (!t || t->kind != Kind::Ship)
    return;
  map->viewer.ownShip = map->viewer.ownShip == id ? QString() : id;
  if (shipChanged)
    shipChanged();
  select(id);
}
void Situation::toggleManaged(QString id) {
  auto t = manager.find(id);
  if (t && manager.setManaged(id, !t->managed)) {
    saveStatus();
    select(id);
  }
}
void Situation::distress(QString id) {
  auto t = manager.find(id);
  if (!t || t->kind != Kind::Ship)
    return;
  QString issue, risk;
  if (!t->distress()) {
    ConsoleDialog d(host);
    d.setWindowTitle("标记模拟遇险");
    auto fields = new QFormLayout(&d);
    auto emergency = new QLineEdit;
    auto risks = new QLineEdit;
    emergency->setPlaceholderText("险情描述");
    risks->setPlaceholderText("风险因素");
    fields->addRow("险情", emergency);
    fields->addRow("风险", risks);
    auto ok = d.button("标记遇险");
    fields->addWidget(ok);
    connect(ok, &QPushButton::clicked, &d, [&] {
      if (!emergency->text().trimmed().isEmpty())
        d.accept();
    });
    if (d.exec() != QDialog::Accepted)
      return;
    issue = emergency->text();
    risk = risks->text();
  } else if (QMessageBox::question(host, "解除模拟遇险",
                                   "解除 " + t->name + " 的模拟遇险标记？") !=
             QMessageBox::Yes)
    return;
  manager.setDistress(id, issue, risk);
  if (rowsChanged)
    rowsChanged({id}, false);
  saveStatus();
  map->changed();
  select(id);
}
void Situation::draft(QString id) {
  auto t = manager.find(id);
  if (!t)
    return;
  ConsoleDialog d(host);
  d.setWindowTitle("发起通信 · 本地草稿");
  d.resize(400, 230);
  auto col = new QVBoxLayout(&d);
  auto label = new QLabel;
  label->setTextFormat(Qt::PlainText);
  label->setText("接收方  " + t->name + "   " + id);
  col->addWidget(label);
  auto key = "drafts/" + id;
  auto edit = new QPlainTextEdit(QSettings().value(key).toString());
  edit->setPlaceholderText("输入通信内容");
  col->addWidget(edit);
  col->addWidget(new QLabel("仅保存本地草稿，尚未接入船岸通信。"));
  auto ok = d.button("保存草稿");
  col->addWidget(ok);
  connect(ok, &QPushButton::clicked, &d, &QDialog::accept);
  if (d.exec() == QDialog::Accepted)
    QSettings().setValue(key, edit->toPlainText());
}
void Situation::contextMenu(MapPick e) {
  auto m = new QMenu(host);
  m->setObjectName("targetContext");
  m->setAttribute(Qt::WA_DeleteOnClose);
  auto id = e.id;
  if (auto t = manager.find(id)) {
    m->addSection(t->name + "   " + id);
    m->addAction("查看属性", this, [this, id] { select(id); });
    m->addAction("定位目标", this, [this, id] { select(id, true); });
    if (!t->fixed()) {
      m->addAction("查看历史航迹", this, [this, id] { history(id); });
      m->addAction(map->following == id ? "停止跟踪" : "跟踪目标", this,
                   [this, id] {
                     if (map->following != id)
                       select(id);
                     follow(id);
                   });
    }
    m->addAction("查看附近救援力量", this, [this, id] { nearby(id); });
    m->addAction("测量目标距离", this,
                 [this, id] { beginTool(Tool::Measure, id); });
    m->addAction("分析出发航线", this,
                 [this, id] { beginTool(Tool::Route, id); });
    m->addSeparator();
    m->addAction("发起通信（草稿）", this, [this, id] { draft(id); });
    if (!t->fixed())
      m->addAction(map->scenario.contains(id) ? "移出推演" : "加入推演", this,
                   [this, id] { toggleParticipant(id); });
    if (t->kind == Kind::Ship) {
      m->addSeparator();
      m->addAction(map->viewer.ownShip == id ? "取消本船" : "设为本船", this,
                   [this, id] { setOwn(id); });
      m->addAction(t->distress() ? "解除模拟遇险" : "标记模拟遇险", this,
                   [this, id] { distress(id); });
    }
  } else if (e.ll) {
    auto ll = *e.ll;
    m->addSection(positionText(ll));
    m->addAction("查询此处冰情", this, [this, ll] { inspectPoint(ll); });
    m->addAction("从这里测距", this, [this, ll] {
      beginTool(Tool::Measure);
      pointAdded(ll, {});
    });
    m->addAction("从这里绘制航线", this, [this, ll] {
      beginTool(Tool::Route);
      pointAdded(ll, {});
    });
    m->addAction("从这里框选范围", this, [this, ll] {
      beginTool(Tool::Box);
      pointAdded(ll, {});
    });
    m->addAction("历史冰情…", this, [this] {
      if (selectDate)
        selectDate();
    });
  } else {
    m->deleteLater();
    return;
  }
  m->popup(map->mapToGlobal(e.pixel.toPoint()));
}
} // namespace borelis
