#include "situation.h"
#include "dialog.h"
#include "geodesy.h"
#include "ice.h"
#include "xlsx.h"

namespace borelis {
Situation::Situation(QWidget *parent, SituationMap *m, const QString &path)
    : QObject(parent), host(parent), map(m), panel(new Inspector(parent)),
      db(path) {
  manager.replace(db.load());
  map->viewer.ownShip = manager.snapshot().initialOwn;
  map->manager = &manager;
  map->pick = [this](MapPick e) { process(e); };
  map->escape = [this] {
    if (editing)
      cancelTool();
    else
      collapse();
  };
  map->finish = [this] { finishTool(); };
  map->freePan = [this] {
    if (map->following.isEmpty())
      return;
    map->following.clear();
    updatePrompt();
    if (page == Page::Detail) {
      auto guard = panel->refreshInPlace();
      inspectTarget();
    }
  };
  panel->closePanel = [this] { collapse(); };
  panel->openList = [this] { openList(); };
  motion.setInterval(125);
  motion.setTimerType(Qt::PreciseTimer);
  connect(&motion, &QTimer::timeout, this, [this] { tick(); });
  dbTime.start();
  environmentTime.start();
  manager.onLand = [this](QPointF ll) {
    auto a = map->landData();
    return a && a->regions && a->regions->at(ll).zone == Zone::Land;
  };
}
Situation::~Situation() {
  motion.stop();
  if (dirty && !sampleMode())
    try {
      db.checkpoint(manager.snapshot());
    } catch (const QString &e) {
      qWarning() << e;
    }
  map->manager = nullptr;
  map->pick = {};
  map->freePan = {};
  map->escape = {};
  map->finish = {};
}
void Situation::install(QBoxLayout *body, QBoxLayout *bar, QBoxLayout *foot,
                        QMenu *data) {
  body->addWidget(panel);
  auto button = [&](QString text) {
    auto b = new QPushButton(text);
    b->setCursor(Qt::PointingHandCursor);
    bar->addWidget(b);
    return b;
  };
  bar->addSpacing(6);
  listButton = button("目标");
  listButton->setCheckable(true);
  listButton->setToolTip("按目标 ID、资源 ID、MMSI 或名称查找  Ctrl+F");
  connect(listButton, &QPushButton::clicked, this, [this] {
    if (page == Page::List)
      collapse();
    else
      openList();
  });
  auto search = new QShortcut(QKeySequence::Find, host);
  connect(search, &QShortcut::activated, this, [this] { openList(); });
  auto esc = new QShortcut(QKeySequence(Qt::Key_Escape), host);
  connect(esc, &QShortcut::activated, this, [this] {
    if (editing)
      cancelTool();
    else if (page != Page::None)
      collapse();
    else
      clearSelection();
  });
  playButton = button("开始模拟");
  playButton->setCheckable(true);
  connect(playButton, &QPushButton::clicked, this,
          [this] { setRunning(!running()); });
  auto toolsButton = button("工具  ▾");
  auto tools = new QMenu(host);
  toolsButton->setMenu(tools);
  clockLabel = new QLabel;
  clockLabel->setStyleSheet("color:#185881;font:12px 'Microsoft YaHei UI';");
  foot->insertWidget(1, clockLabel);
  installMenus(data, tools);
}
void Situation::installMenus(QMenu *data, QMenu *tools) {
  addTools(tools);
  data->addAction("载入目标数据 (.json / .xlsx)", this,
                  [this] { importFile(); });
  data->addAction("粘贴 JSON 更新", this, [this] { jsonDialog(); });
  data->addAction("导出当前快照 (.json)", this, [this] { exportFile(); });
  data->addAction("打开运行数据库目录", this, [] {
    QDesktopServices::openUrl(
        QUrl::fromLocalFile(QFileInfo(Store::defaultPath()).absolutePath()));
  });
  data->addSeparator();
  updateControls();
  map->changed();
}
void Situation::addTools(QMenu *tools) {
  tools->addAction("查询经纬度", this, [this] { coordinateDialog(); });
  tools->addAction("按 ID 高亮多项目标…", this, [this] {
    auto text = QInputDialog::getMultiLineText(
        host, "按 ID 高亮",
        "输入船舶、站点或资源 ID，用空格、逗号或换行分隔。");
    auto ids =
        text.split(QRegularExpression("[,，、;；\\s]+"), Qt::SkipEmptyParts);
    if (!ids.isEmpty())
      highlightIds(ids);
  });
  tools->addAction("地图两点测距", this, [this] { beginTool(Tool::Measure); });
  tools->addAction("航线冰情分析", this, [this] { beginTool(Tool::Route); });
  tools->addAction("范围冰情统计", this, [this] { beginTool(Tool::Box); });
  tools->addAction("历史冰情…", this, [this] {
    if (selectDate)
      selectDate();
  });
  tools->addSeparator();
  auto speed = tools->addMenu("模拟倍速");
  auto group = new QActionGroup(speed);
  for (int rate : {1, 10, 60, 300, 600}) {
    auto action = speed->addAction(QString("%1 倍").arg(rate), this,
                                   [this, rate] { setSpeed(rate); });
    action->setCheckable(true);
    group->addAction(action);
    rates.insert(rate, action);
    action->setChecked(rate == multiplier);
  }
  tools->addAction("推演名单", this, [this] { openList("@"); });
  tools->addAction("清空推演名单", this, [this] {
    auto previous = map->scenario.values();
    map->scenario.clear();
    if (rowsChanged)
      rowsChanged(previous, false);
    updateControls();
    map->redrawSymbols();
    if (page == Page::Detail)
      inspectTarget();
    else if (page == Page::List && !listRequested)
      openList();
  });
  tools->addAction("停止跟踪并隐藏航迹", this, [this] {
    map->following.clear();
    map->trails.clear();
    updatePrompt();
    if (page == Page::Detail)
      inspectTarget();
  });
  symbols = tools->addAction("显示目标图标");
  symbols->setCheckable(true);
  symbols->setChecked(true);
  connect(symbols, &QAction::toggled, this, [this](bool on) {
    map->showTargets = on;
    if (controlsChanged)
      controlsChanged();
    map->clearHover();
    map->changed();
    if (!on && !map->following.isEmpty()) {
      map->following.clear();
      updatePrompt();
      if (page == Page::Detail)
        inspectTarget();
    }
  });
}
void Situation::setTargetsVisible(bool value) {
  if (symbols)
    symbols->setChecked(value);
  else {
    map->showTargets = value;
    map->changed();
  }
}
void Situation::locateOwn() {
  auto id = map->viewer.ownShip;
  if (!manager.find(id)) {
    map->notify("当前没有设置本船");
    return;
  }
  collapse();
  setTargetsVisible(true);
  map->selected = current = id;
  map->following.clear();
  locate(id);
  updatePrompt();
}
void Situation::checkpoint() {
  if (dirty && !sampleMode()) {
    db.checkpoint(manager.snapshot());
  }
  dirty = false;
  dbTime.restart();
}
void Situation::saveStatus() {
  dirty = true;
  try {
    checkpoint();
  } catch (const QString &e) {
    motion.stop();
    updateControls();
    showError("数据库写入失败，请保留当前窗口并检查剩余空间。\n" + e);
  }
}
void Situation::showError(QString msg) {
  QMessageBox::warning(host, "Borelis v" + QCoreApplication::applicationVersion(), msg);
}
void Situation::setSpeed(int value) {
  if (running())
    tick();
  multiplier = value;
  if (auto a = rates.value(value))
    a->setChecked(true);
  updateControls();
}
void Situation::setRunning(bool on) {
  if (on == running())
    return;
  if (on) {
    if (!map->landData()) {
      updateControls();
      showError("请等待陆地底图加载完成后再开始模拟。");
      return;
    }
    if (!map->landData()->regions ||
        map->landData()->regions->originals().empty()) {
      updateControls();
      showError("当前底图缺少陆地面，无法判断船舶是否进入陆地。请在地图数据中选"
                "择陆地面或底图目录。");
      return;
    }
    wallTime.start();
    motion.start();
  } else {
    motion.stop();
    step(std::min<qint64>(wallTime.restart(), 1000) * multiplier);
    saveStatus();
  }
  updateControls();
}
void Situation::tick() {
  qint64 elapsed = wallTime.restart();
  step(std::min<qint64>(elapsed, 1000) * multiplier);
  if (dbTime.elapsed() >= 5000)
    saveStatus();
}
void Situation::step(qint64 ms) {
  manager.advance(ms, map->scenario);
  dirty = true;
  if (auto t = manager.find(map->following); t && map->inDomain(t->state.ll))
    map->focus(t->state.ll, map->camera().zoom);
  else
    map->redrawSymbols();
  updateControls();
  if (page == Page::Detail)
    refreshDetails(environmentTime.elapsed() >= 1500);
}
void Situation::compactToolbar(bool value) {
  compact = value;
  updateControls();
}
void Situation::updateControls() {
  if (controlsChanged)
    controlsChanged();
  if (!listButton)
    return;
  listButton->setText(compact ? QString("目标")
                              : QString("目标 %1").arg(manager.all().size()));
  listButton->setChecked(page == Page::List);
  playButton->setChecked(running());
  playButton->setText(compact ? (running() ? "暂停" : "模拟")
                              : (running() ? "暂停模拟" : "开始模拟"));
  auto clock =
      QDateTime::fromMSecsSinceEpoch(manager.snapshot().utcMs, QTimeZone::UTC);
  QString scope = map->scenario.isEmpty()
                      ? "全部动态目标"
                      : QString("%1 个推演目标").arg(map->scenario.size());
  playButton->setToolTip(scope + "  " + QString::number(multiplier) + " 倍速");
  clockLabel->setText(
      QString("演练  %1  %2×%3")
          .arg(clock.toString(compact ? "HH:mm:ss" : "MM-dd HH:mm:ss 'UTC'"))
          .arg(multiplier)
          .arg(map->scenario.isEmpty() || compact
                   ? QString()
                   : QString("   %1 项").arg(map->scenario.size())));
  clockLabel->setToolTip("模拟时钟  " + clock.toString(Qt::ISODate) + "\n" +
                         scope);
}
void Situation::layerChanged(MapData a) {
  auto guard = panel->refreshInPlace();
  if (a && !sampleMode()) {
    auto path =
        QDir(iceFolder()).filePath(a->iceDate.toString(Qt::ISODate) + ".zip");
    if (QFile::exists(path)) {
      try {
        db.recordIce({a->iceDate, "USNIC Arctic MIZ", path, a->sha256,
                      a->marginalCount, a->packCount});
      } catch (const QString &e) {
        showError("冰图已加载，版本登记失败\n" + e);
      }
    }
  }
  if (page == Page::Detail) {
    int y = panel->scrollPosition();
    inspectTarget();
    panel->restoreScroll(y);
  } else if (page == Page::Point && point)
    inspectPoint(*point);
  else if (!editing && page == Page::Area)
    renderArea();
  else if (!editing && page == Page::Route)
    renderRoute();
  else if (!editing && page == Page::Measure)
    renderMeasure();
  map->clearHover();
}
void Situation::landChanged(MapData) {
  auto guard = panel->refreshInPlace();
  if (page == Page::Detail)
    refreshDetails();
  if (page == Page::Point && point)
    inspectPoint(*point);
}
void Situation::projectionChanged() {
  map->cancelGesture();
  if (auto t = manager.find(map->following); t && map->inDomain(t->state.ll))
    map->focus(t->state.ll, map->camera().zoom);
  updatePrompt();
  if (page == Page::Detail)
    refreshDetails(false);
}
void Situation::updatePrompt() {
  if (editing) {
    switch (map->tool) {
    case Tool::Ice:
      map->prompt = "单击海图查询冰情   Esc 取消";
      break;
    case Tool::Coordinates:
      map->prompt = "单击海图拾取坐标   Esc 取消";
      break;
    case Tool::Measure:
      map->prompt = map->points.isEmpty() ? "单击起点   Esc 取消"
                                          : "单击目标或地图设置终点   Esc 取消";
      break;
    case Tool::Route:
      map->prompt = QString("已选 %1 点   单击加点，双击完成，右键撤销")
                        .arg(map->points.size());
      break;
    case Tool::Box:
      map->prompt = map->points.isEmpty() ? "选择经纬度范围的第一个角点"
                                          : "选择对角点   按较短经度跨度统计";
      break;
    default:
      break;
    }
  } else if (auto t = manager.find(map->selected);
             t && !map->inDomain(t->state.ll))
    map->prompt = t->name + " 在北极圆图范围外，可切换世界展开图";
  else if (auto t = manager.find(map->following))
    map->prompt = "跟踪  " + t->name + "   拖动解除";
  else
    map->prompt.clear();
  map->redrawSymbols();
  if (map->promptChanged)
    map->promptChanged();
}
void Situation::resetMode() {
  map->cancelGesture();
  if (listButton)
    listButton->setChecked(false);
  ++environmentSerial;
  map->editingTool = editing = false;
  point.reset();
  map->probe.reset();
  map->tool = Tool::Explore;
  map->guides.reset();
  map->showGuides = false;
  map->routeParts.clear();
  map->points.clear();
  measuredFrom.clear();
  measuredTo.clear();
  map->highlighted.clear();
  map->clearHover();
  updatePrompt();
}
void Situation::clearSelection() {
  current.clear();
  map->selected.clear();
  map->following.clear();
  collapse();
}
void Situation::collapse() {
  resetMode();
  page = Page::None;
  panel->hide();
  if (closed)
    closed();
  map->setFocus();
}
void Situation::changePosition(QPointF ll, double zoom) {
  if (!map->inDomain(ll) && switchProjection)
    switchProjection(true);
  map->focus(ll, zoom);
}
void Situation::locate(QString id) {
  auto t = manager.find(id);
  if (!t)
    return;
  // Opening details can be animating back to the ordinary polar cap.
  // A target picked in its expanded margin remains reachable in world view.
  if (!map->isWorld() && t->state.ll.y() < rim && switchProjection)
    switchProjection(true);
  map->focus(t->state.ll, map->isWorld() ? 32. : 7.);
}
void Situation::select(QString id, bool zoom) {
  auto t = manager.find(id);
  if (!t)
    return;
  if (t->id != map->following)
    map->following.clear();
  current = t->id;
  map->selected = current;
  resetMode();
  if (!map->showTargets)
    symbols->setChecked(true);
  inspectTarget();
  host->layout()->activate();
  if (zoom)
    locate(current);
  else if (map->inDomain(t->state.ll) &&
           !map->containsChart(map->screenPoint(t->state.ll)))
    map->focus(t->state.ll, map->camera().zoom);
  updatePrompt();
}
void Situation::selectFromList(QString id) {
  auto t = manager.find(id);
  if (!t)
    return;
  select(t->id);
  // List browsing keeps regional context. Double click and the explicit
  // locate action retain the original close-up scales.
  changePosition(t->state.ll,
                 map->isWorld() || !map->inDomain(t->state.ll) ? 3.4 : 2.6);
}
void Situation::process(MapPick e) {
  if (editing) {
    if (e.gesture == Gesture::Menu) {
      if (!map->points.isEmpty())
        map->points.removeLast();
      else
        cancelTool();
      if (editing) {
        if (map->points.isEmpty())
          measuredFrom.clear();
        panel->value("points", QString::number(map->points.size()));
        panel->value("last", map->points.isEmpty()
                                 ? "—"
                                 : positionText(map->points.constLast(), 3));
        updatePrompt();
      }
    } else if (e.gesture == Gesture::DoubleClick) {
      if (map->tool == Tool::Route)
        finishTool();
    } else if (e.ll) {
      if (map->tool == Tool::Ice || map->tool == Tool::Coordinates) {
        bool coord = map->tool == Tool::Coordinates;
        auto pos = *e.ll;
        if (coord) {
          collapse();
          map->probe = pos;
          map->tool = Tool::Coordinates;
          map->prompt = positionText(pos, 6);
          if (map->promptChanged)
            map->promptChanged();
          map->redrawSymbols();
        } else
          inspectPoint(pos);
      } else
        pointAdded(*e.ll, e.id);
    }
    return;
  }
  if (e.gesture == Gesture::Menu) {
    contextMenu(e);
    return;
  }
  if (!e.id.isEmpty()) {
    select(e.id, e.gesture == Gesture::DoubleClick);
    return;
  }
  if (!e.ll) {
    clearSelection();
    return;
  }
  if (e.gesture == Gesture::DoubleClick) {
    if (toggleFocus)
      toggleFocus();
    else
      changePosition(*e.ll, map->camera().zoom * 2);
    return;
  }
  if (map->hasIceLayer() && map->iceData()->regions &&
      map->iceData()->regions->at(*e.ll).zone != Zone::Outside &&
      !manager.onLand(*e.ll)) {
    inspectPoint(*e.ll);
    return;
  }
  clearSelection();
}
void Situation::switchSample(std::optional<Dataset> data) {
  if (data.has_value() == sampleMode())
    return;
  setRunning(false);
  checkpoint();
  clearSelection();
  if (data) {
    saved.emplace(SavedScene{manager.snapshot(), map->viewer, map->trails,
                             map->scenario});
    manager.replace(std::move(*data));
    map->viewer.ownShip = manager.snapshot().initialOwn;
    map->trails.clear();
    map->scenario.clear();
  } else {
    manager.replace(std::move(saved->data));
    map->viewer = std::move(saved->viewer);
    map->trails = std::move(saved->trails);
    map->scenario = std::move(saved->participants);
    saved.reset();
  }
  if (shipChanged)
    shipChanged();
  if (rowsChanged)
    rowsChanged({}, true);
  updateControls();
  map->changed();
}
void Situation::commit(Packet packet) {
  if (!packet.snapshot && packet.changed.isEmpty())
    return;
  setRunning(false);
  checkpoint();
  if (!sampleMode())
    db.commit(packet);
  manager.replace(std::move(packet.data));
  if (packet.snapshot) {
    map->viewer.ownShip = manager.snapshot().initialOwn;
    map->trails.clear();
    map->scenario.clear();
    if (rowsChanged)
      rowsChanged({}, true);
    clearSelection();
  } else {
    if (rowsChanged)
      rowsChanged(packet.changed, false);
    if (page == Page::Detail &&
        (packet.changed.contains(current) ||
         packet.stateOnly.size() != packet.changed.size())) {
      auto guard = panel->refreshInPlace();
      int y = panel->scrollPosition();
      inspectTarget();
      panel->restoreScroll(y);
    } else if (page == Page::List && !listRequested)
      openList();
    if (auto t = manager.find(map->following))
      changePosition(t->state.ll, map->camera().zoom);
  }
  if (shipChanged)
    shipChanged();
  updateControls();
  map->changed();
}
QStringList Situation::acceptJson(const QByteArray &bytes) {
  auto packet = decodePacket(bytes, manager.snapshot());
  auto ids = packet.changed;
  commit(std::move(packet));
  return ids;
}
bool Situation::requestImport(Packet packet) {
  if (!packet.snapshot && packet.changed.isEmpty()) {
    map->notify("已接收该版本，无需重复更新");
    return true;
  }
  if (packet.snapshot) {
    auto msg =
        sampleMode()
            ? QString("将替换临时样例的目标和航迹。退出样例后恢复原数据。是否继"
                      "续？")
            : QString("将载入 %1 个目标，替换当前目标和历史航迹。程序会先备份 "
                      "SQLite 数据库，冰图保持不变。是否继续？")
                  .arg(packet.data.objects.size());
    if (QMessageBox::question(host, "载入全量快照", msg,
                              QMessageBox::Yes | QMessageBox::Cancel,
                              QMessageBox::Cancel) != QMessageBox::Yes)
      return false;
  }
  auto ids = packet.changed;
  bool full = packet.snapshot;
  commit(std::move(packet));
  if (full) {
    openList();
    map->notify(sampleMode() ? "已载入临时快照，退出样例后恢复原数据"
                             : "已备份数据库并载入全量快照");
  } else {
    if (page == Page::None && map->selected.isEmpty())
      select(ids.first(), true);
    map->notify(QString("已更新 %1 个目标   %2")
                    .arg(ids.size())
                    .arg(ids.mid(0, 3).join(" · ")));
  }
  return true;
}
void Situation::offerImport(const QString &file) {
  if (file.isEmpty())
    return;
  setRunning(false);
  try {
    if (file.endsWith(".xlsx", Qt::CaseInsensitive)) {
      Packet packet;
      packet.data = importWorkbook(file);
      packet.snapshot = true;
      requestImport(std::move(packet));
    } else
      requestImport(decodePacket(readPacket(file), manager.snapshot()));
  } catch (const QString &e) {
    showError("载入失败，保留原有态势。\n" + e);
  }
}
void Situation::importFile() {
  offerImport(QFileDialog::getOpenFileName(
      host, "载入 JSON 快照、增量包或 Excel 维护表", {},
      "目标数据 (*.json *.xlsx)"));
}
void Situation::exportFile() {
  auto path = QFileDialog::getSaveFileName(host, "导出当前态势快照",
                                           "targets.json", "JSON (*.json)");
  if (path.isEmpty())
    return;
  QSaveFile out(path);
  auto data = encodeSnapshot(manager.snapshot());
  if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size() ||
      !out.commit())
    showError("导出失败 " + out.errorString());
}
void Situation::jsonDialog() {
  setRunning(false);
  ConsoleDialog dialog(host);
  dialog.setWindowTitle("接收 JSON 数据");
  dialog.resize(625, 490);
  auto layout = new QVBoxLayout(&dialog);
  layout->setContentsMargins(18, 18, 18, 18);
  layout->setSpacing(12);
  auto row = new QHBoxLayout;
  auto title = new QLabel(sampleMode() ? "演练样例  /  仅本轮有效"
                                       : "目标数据  /  JSON");
  title->setStyleSheet("font-size:18px;font-weight:600;color:#ffdb32");
  row->addWidget(title);
  row->addStretch();
  auto example = dialog.button("填入增量示例", false);
  row->addWidget(example);
  layout->addLayout(row);
  auto help = new QLabel(
      "patch 按目标 ID 更新字段，snapshot 替换全量目标。时间使用 UTC。");
  help->setWordWrap(true);
  layout->addWidget(help);
  auto edit = new QPlainTextEdit;
  edit->setObjectName("packet");
  edit->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
  edit->setStyleSheet("QPlainTextEdit{font:14px Consolas;padding:9px;}");
  edit->setPlaceholderText("粘贴一条 JSON 报文，或点击右上角填入示例。");
  edit->setTabChangesFocus(true);
  layout->addWidget(edit, 1);
  auto issue = new QLabel;
  issue->setTextFormat(Qt::PlainText);
  issue->setWordWrap(true);
  issue->setObjectName("validation");
  layout->addWidget(issue);
  auto choices = new QHBoxLayout;
  choices->addStretch();
  auto cancel = dialog.button("取消", false);
  choices->addWidget(cancel);
  auto ok = dialog.button("应用更新");
  ok->setObjectName("apply");
  ok->setAutoDefault(false);
  choices->addWidget(ok);
  layout->addLayout(choices);
  auto id = map->selected;
  if (auto t = manager.find(id); !t || t->fixed())
    id = map->viewer.ownShip;
  if (id.isEmpty())
    for (const auto &t : manager.all())
      if (!t.fixed()) {
        id = t.id;
        break;
      }
  example->setEnabled(!id.isEmpty());
  example->setObjectName("example");
  connect(example, &QPushButton::clicked, &dialog, [&] {
    auto t = manager.find(id);
    if (!t)
      return;
    auto utc = QDateTime::fromMSecsSinceEpoch(manager.snapshot().utcMs + 1000,
                                              QTimeZone::UTC)
                   .toString(Qt::ISODateWithMs);
    auto heading = std::fmod(t->state.heading + 10., 360.);
    edit->setPlainText(QString::fromUtf8(
        QJsonDocument(
            QJsonObject{{"version", 1},
                        {"mode", "patch"},
                        {"utc", utc},
                        {"targets", QJsonArray{QJsonObject{
                                        {"id", id}, {"headingDeg", heading}}}}})
            .toJson()));
    edit->setFocus();
  });
  auto error = [&](QString msg) {
    issue->setStyleSheet("color:#ff8273");
    issue->setText(msg.left(400));
    ok->setEnabled(false);
  };
  QTimer check;
  check.setSingleShot(true);
  check.setInterval(180);
  auto reset = [&] {
    ok->setEnabled(false);
    example->setEnabled(!id.isEmpty() && edit->document()->isEmpty());
    issue->clear();
    if (edit->document()->isEmpty())
      check.stop();
    else
      check.start();
  };
  connect(edit, &QPlainTextEdit::textChanged, &dialog, reset);
  connect(&check, &QTimer::timeout, &dialog, [&] {
    try {
      auto packet =
          decodePacket(edit->toPlainText().toUtf8(), manager.snapshot());
      issue->setStyleSheet("color:#6be3ce");
      if (packet.snapshot)
        issue->setText(
            QString(sampleMode()
                        ? "全量快照   %1 个目标   仅替换临时样例"
                        : "全量快照   %1 个目标   应用前将确认并备份当前数据库")
                .arg(packet.data.objects.size()));
      else if (packet.changed.isEmpty())
        issue->setText("该版本已接收，没有新的变化。");
      else
        issue->setText(QString("验证通过   更新 %1 个目标   %2")
                           .arg(packet.changed.size())
                           .arg(packet.changed.mid(0, 4).join(" · ")));
      ok->setEnabled(packet.snapshot || !packet.changed.isEmpty());
    } catch (const QString &e) {
      error(e);
    }
  });
  connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
  reset();
  connect(ok, &QPushButton::clicked, &dialog, [&] {
    try {
      auto packet =
          decodePacket(edit->toPlainText().toUtf8(), manager.snapshot());
      if (requestImport(std::move(packet)))
        dialog.accept();
    } catch (const QString &e) {
      error(e);
    }
  });
  edit->setFocus();
  dialog.exec();
}
} // namespace borelis
