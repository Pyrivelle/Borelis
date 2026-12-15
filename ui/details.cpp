#include "geodesy.h"
#include "situation.h"
#include <QtConcurrent>
namespace borelis {
namespace {
QString kmText(double n) { return QString::number(n, 'f', 1) + " km"; }
QString when(qint64 ms) {
  return QDateTime::fromMSecsSinceEpoch(ms, QTimeZone::UTC)
      .toString("MM-dd HH:mm:ss");
}
QIcon badge(const Target &t, bool own) {
  QPixmap image(64, 64);
  image.setDevicePixelRatio(2);
  image.fill(Qt::transparent);
  QPainter painter(&image);
  painter.translate(16, 16);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setPen(Qt::NoPen);
  auto tint = SituationMap::color(t, own);
  tint.setAlpha(24);
  painter.setBrush(tint);
  painter.drawEllipse(QPointF(), 16., 16.);
  SituationMap::icon(painter, t, own, 0);
  painter.end();
  return QIcon(image);
}
} // namespace
void Situation::openList(QString query) {
  resetMode();
  page = Page::List;
  listButton->setChecked(true);
  bool roster = query == "@";
  panel->start(roster ? "推演名单" : "海上目标",
               roster ? "仅名单中的动态目标参与下一次模拟"
                      : "按名称、目标 ID、MMSI 或资源 ID 查找");
  panel->showBack(roster);
  auto search = new QLineEdit;
  search->setObjectName("search");
  search->setPlaceholderText("搜索目标，如 R001");
  search->setClearButtonEnabled(true);
  if (!roster)
    search->setText(query);
  panel->add(search);
  auto count = panel->note("");
  auto list = new QListWidget;
  list->setObjectName("results");
  list->setIconSize(QSize(32, 32));
  list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  list->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
  panel->add(list, 1);
  auto fill = [=](QString q) {
    previousQuery = roster ? "@" : q;
    list->clear();
    auto ids = manager.search(q);
    std::stable_sort(ids.begin(), ids.end(), [this](auto &a, auto &b) {
      auto order = [&](auto id) {
        auto t = manager.find(id);
        return t->distress()               ? 0
               : id == map->viewer.ownShip ? 1
               : t->resource()             ? 2
               : t->fixed()                ? 4
                                           : 3;
      };
      return order(a) < order(b);
    });
    for (auto id : ids) {
      const auto &t = *manager.find(id);
      if (roster && !map->scenario.contains(id))
        continue;
      auto role = map->viewer.roles(t);
      QString info = t.id;
      if (t.resource() && t.id != t.rescue.resourceId)
        info += " / " + t.rescue.resourceId;
      info += "   " + (t.distress()   ? t.status()
                       : t.aircraft() ? t.typeName()
                                      : role.join(" / "));
      info = list->fontMetrics().elidedText(info, Qt::ElideRight, 238);
      auto item = new QListWidgetItem(
          badge(t, map->viewer.ownShip == id),
          list->fontMetrics().elidedText(t.name, Qt::ElideRight, 238) + "\n" +
              info,
          list);
      item->setData(Qt::UserRole, id);
      item->setToolTip(t.typeName() + "  " + positionText(t.state.ll));
      if (t.distress())
        item->setForeground(QColor("#c2233d"));
    }
    count->setText(
        QString("%1 个目标   单击定位并查看属性").arg(list->count()));
    if (!list->count())
      count->setText(roster ? "当前没有指定参与者，模拟将使用全部动态目标。"
                            : "没有匹配的目标");
  };
  connect(search, &QLineEdit::textChanged, list, fill);
  auto go = [this](QListWidgetItem *item) {
    if (item)
      select(item->data(Qt::UserRole).toString(), true);
  };
  connect(list, &QListWidget::itemClicked, this, go);
  connect(search, &QLineEdit::returnPressed, list, [=] {
    auto exact = manager.find(search->text());
    if (exact && (!roster || map->scenario.contains(exact->id)))
      select(exact->id, true);
    else
      go(list->item(0));
  });
  fill(search->text());
  search->setFocus();
}
void Situation::inspectTarget() {
  auto *t = manager.find(current);
  if (!t) {
    clearSelection();
    return;
  }
  page = Page::Detail;
  auto id = current;
  const auto &s = t->state;
  panel->start(t->name, map->viewer.roles(*t).join("  /  "),
               map->color(*t, map->viewer.ownShip == id));
  if (t->fixed())
    panel->actions(
        "定位站点", [this, id] { locate(id); }, "附近力量",
        [this, id] { nearby(id); });
  else
    panel->actions(
        "定位目标", [this, id] { locate(id); },
        map->following == id ? "停止跟踪" : "跟踪目标",
        [this, id] { follow(id); });
  if (t->distress()) {
    panel->section("遇险信息");
    panel->row("遇险时间 UTC",
               s.distressUtc.toUTC().toString("yyyy-MM-dd HH:mm"));
    panel->row("险情", s.emergency);
    panel->row("风险因素", s.risks);
  }
  panel->section(t->fixed()      ? "站点资料"
                 : t->aircraft() ? "航空器状态"
                                 : "船舶与航行状态");
  panel->row("目标 ID", t->id);
  if (!t->fixed())
    panel->row("类型", t->typeName());
  if (t->kind == Kind::Ship)
    panel->row("MMSI", t->mmsi);
  panel->row("经纬度", positionText(s.ll, 3), "ll");
  if (t->fixed()) {
    panel->row("管辖区域", t->jurisdiction);
    panel->row("联系方式", t->contact);
    panel->row("保障能力", t->support);
    panel->section("所属救援力量");
    bool found = false;
    for (auto &asset : manager.all())
      if (asset.rescue.stationId == id) {
        found = true;
        panel->action(asset.name + "   " + asset.rescue.resourceId,
                      [this, key = asset.id] { select(key, true); });
      }
    if (!found)
      panel->note("该站点未登记资源");
  } else {
    panel->row("速度 / 航向",
               speedText(s.knots) + "   " + headingText(s.heading), "motion");
    panel->row(t->aircraft() ? "任务状态" : "航行状态",
               t->aircraft() ? t->rescue.task : s.navigation, "nav");
    panel->row("更新 UTC", when(t->updatedMs), "utc");
    if (t->kind == Kind::Ship)
      panel->row("通信状态", s.link);
  }
  if (t->resource()) {
    auto &c = t->rescue;
    panel->section("救援能力");
    panel->row("资源 ID", c.resourceId);
    if (auto base = manager.find(c.stationId))
      panel->row("所属站点", base->name);
    if (!t->aircraft()) {
      panel->row("任务状态", c.task);
      panel->row("破冰厚度", c.iceMeters == 0
                                 ? "无破冰能力"
                                 : QString::number(c.iceMeters, 'f', 2) + " m");
    }
    panel->row("航程", kmText(c.rangeKm));
    panel->row("可接收人数", QString::number(c.capacity) + " 人");
    panel->row("作业能力", c.services);
  }
  if (!t->fixed())
    environmentRows(s.ll);
  if (t->kind == Kind::Ship) {
    panel->section("人员、设备与通信");
    panel->row("在船人员", QString::number(t->crew) + " 人");
    panel->row("主要设备", t->equipment);
    panel->row("通信设备", t->communications);
  }
  targetActions(*t);
}
void Situation::refreshDetails(bool environment) {
  if (page != Page::Detail)
    return;
  auto t = manager.find(current);
  if (!t)
    return;
  auto &s = t->state;
  panel->value("ll", positionText(s.ll, 3));
  panel->value("motion", speedText(s.knots) + "   " + headingText(s.heading));
  panel->value("utc", when(t->updatedMs));
  panel->value("nav", t->aircraft() ? t->rescue.task : s.navigation);
  panel->value("trail", QString("%1 个采样点").arg(t->track.size()));
  if (environment && !t->fixed())
    updateEnvironment(s.ll);
}
void Situation::targetActions(const Target &t) {
  auto id = t.id;
  if (!t.fixed()) {
    panel->section("历史航迹");
    panel->row("已记录", QString("%1 个采样点").arg(t.track.size()), "trail");
    panel->actions(
        map->trails.contains(id) ? "隐藏航迹" : "显示航迹",
        [this, id] { toggleTrail(id); }, "查看轨迹点",
        [this, id] { history(id); });
  }
  panel->section("快捷操作");
  panel->actions(
      "附近救援力量", [this, id] { nearby(id); }, "测量距离",
      [this, id] { beginTool(Tool::Measure, id); });
  panel->actions(
      "通信草稿", [this, id] { draft(id); }, "从这里绘航线",
      [this, id] { beginTool(Tool::Route, id); });
  if (!t.fixed())
    panel->action(map->scenario.contains(id) ? "移出推演" : "加入推演",
                  [this, id] { toggleParticipant(id); });
  if (t.kind == Kind::Ship) {
    panel->actions(
        map->viewer.ownShip == id ? "取消本船" : "设为本船",
        [this, id] { setOwn(id); }, t.managed ? "取消管理" : "设为受管理",
        [this, id] { toggleManaged(id); });
    panel->action(t.distress() ? "解除模拟遇险" : "标记模拟遇险",
                  [this, id] { distress(id); });
  }
}
void Situation::environmentRows(QPointF ll) {
  panel->section("所处环境");
  auto a = map->iceData();
  panel->row("区域", "查询中…", "zone");
  panel->row("海冰密集度", "—", "density");
  panel->row("距最近冰缘", "—", "edge");
  panel->row("距密集冰边界", "—", "pack");
  panel->row("冰图日期", a ? a->iceDate.toString(Qt::ISODate) : "尚无冰图");
  panel->row("来源", a ? "USNIC  /  Arctic MIZ" : "—");
  panel->row("冰区要素", "—", "feature");
  guideButton =
      panel->action(map->showGuides ? "隐藏冰缘连线" : "在地图上标出最近冰缘",
                    [this] { toggleGuides(); });
  guideButton->setObjectName("iceGuides");
  guideButton->setEnabled(false);
  map->guides.reset();
  updateEnvironment(ll);
}
void Situation::toggleGuides() {
  if (!map->guides || !guideButton)
    return;
  map->showGuides = !map->showGuides;
  guideButton->setText(map->showGuides ? "隐藏冰缘连线"
                                       : "在地图上标出最近冰缘");
  if (map->showGuides) {
    const auto &g = *map->guides;
    if (!map->inDomain(g.origin) ||
        (g.ice.valid() && !map->inDomain(g.ice.ll)) ||
        (g.pack.valid() && !map->inDomain(g.pack.ll)))
      switchProjection(true);
    auto origin = map->screenPoint(g.origin);
    double zoom = 256.;
    for (const auto &edge : {g.ice, g.pack})
      if (edge.valid()) {
        auto offset = (map->screenPoint(edge.ll) - origin) / map->camera().zoom;
        zoom = std::min(
            {zoom, map->width() * .31 / std::max(.1, std::abs(offset.x())),
             map->height() * .31 / std::max(.1, std::abs(offset.y()))});
      }
    if (zoom < 1)
      map->reset();
    else
      map->focus(g.origin, zoom);
  }
  map->redrawSymbols();
}
void Situation::updateEnvironment(QPointF ll) {
  environmentTime.restart();
  auto serial = ++environmentSerial;
  auto a = map->iceData();
  bool land = manager.onLand(ll);
  if (land || !a || !a->regions || ll.y() < 0) {
    map->guides.reset();
    if (guideButton)
      guideButton->setEnabled(false);
    map->redrawSymbols();
    panel->value("zone", land         ? "陆地"
                         : ll.y() < 0 ? "北极产品范围外"
                                      : "暂无冰图");
    for (auto key : {"density", "edge", "pack", "feature"})
      panel->value(key, "—");
    return;
  }
  auto watcher = new QFutureWatcher<Environment>(this);
  connect(
      watcher, &QFutureWatcher<Environment>::finished, this,
      [this, watcher, serial, ll] {
        auto e = watcher->result();
        watcher->deleteLater();
        if (serial != environmentSerial)
          return;
        panel->value("zone", zoneName(e.hit.zone));
        panel->value("density", concentration(e.hit.zone));
        panel->value("edge", e.iceEdge.valid() ? kmText(e.iceEdge.km) : "—");
        panel->value("pack", e.packEdge.valid() ? kmText(e.packEdge.km) : "—");
        panel->value(
            "feature",
            e.hit.sourceId < 0
                ? "—"
                : QString("FID %1   %2")
                      .arg(e.hit.sourceId)
                      .arg(e.hit.zone == Zone::Pack ? "CT81" : "CT18"));
        map->guides = IceGuides{ll, e.iceEdge, e.packEdge};
        if (guideButton)
          guideButton->setEnabled(e.iceEdge.valid() || e.packEdge.valid());
        if (map->showGuides)
          map->redrawSymbols();
      });
  watcher->setFuture(
      QtConcurrent::run([a, ll] { return a->regions->query(ll); }));
}
void Situation::inspectPoint(QPointF p) {
  map->selected.clear();
  map->following.clear();
  current.clear();
  resetMode();
  page = Page::Point;
  point = p;
  map->probe = p;
  panel->start("冰情查询", "WGS 84   地理坐标");
  panel->row("经度", QString::number(p.x(), 'f', 6) + "°");
  panel->row("纬度", QString::number(p.y(), 'f', 6) + "°");
  environmentRows(p);
  panel->actions(
      "定位此处", [this, p] { changePosition(p, map->isWorld() ? 26. : 6.); },
      "输入坐标", [this] { coordinateDialog(); });
  panel->actions(
      "历史冰情",
      [this] {
        if (selectDate)
          selectDate();
      },
      "范围统计", [this] { beginTool(Tool::Box); });
  panel->action("从这里绘制航线", [this, p] {
    beginTool(Tool::Route);
    pointAdded(p, {});
  });
  panel->note("冰区面外仅表示当前产品未覆盖该点，不能据此判定无冰。");
  map->redrawSymbols();
}
void Situation::frameTargets(const QSet<QString> &ids) {
  QList<QPointF> positions;
  bool world = false;
  for (const auto &id : ids)
    if (auto t = manager.find(id)) {
      positions << t->state.ll;
      if (!map->inDomain(t->state.ll))
        world = true;
    }
  if (world)
    switchProjection(true);
  if (!map->showTargets)
    symbols->setChecked(true);
  host->layout()->activate();
  map->fit(positions);
  updatePrompt();
}
QStringList Situation::highlightIds(const QStringList &ids) {
  clearSelection();
  page = Page::Matches;
  QStringList results, missing;
  for (const auto &id : ids) {
    if (auto t = manager.find(id)) {
      if (!map->highlighted.contains(t->id))
        results.append(t->id);
      map->highlighted.insert(t->id);
    } else
      missing.append(id);
  }
  panel->start("匹配目标", QString("输入 %1 个 ID   匹配 %2 个独立目标")
                               .arg(ids.size())
                               .arg(results.size()));
  if (!missing.isEmpty())
    panel->note("未找到   " + missing.join("、"));
  panel->action("清除高亮", [this] { collapse(); });
  for (const auto &id : results) {
    const auto &t = *manager.find(id);
    auto key = t.resource() && t.rescue.resourceId != id
                   ? id + " / " + t.rescue.resourceId
                   : id;
    panel->action(key + "    " + t.name, [this, id] { select(id, true); });
    panel->note(t.typeName() + "   " + t.status());
  }
  frameTargets(map->highlighted);
  return missing;
}
void Situation::nearby(QString id, double radius) {
  auto t = manager.find(id);
  if (!t)
    return;
  id = t->id;
  map->following.clear();
  resetMode();
  map->selected = current = id;
  page = Page::Nearby;
  updatePrompt();
  panel->start("附近救援力量", t->name + "   WGS 84 测地距离");
  panel->action("返回目标属性", [this, id] { select(id); });
  auto spin = new QSpinBox;
  spin->setRange(1, 20100);
  spin->setSuffix(" km");
  spin->setValue(int(radius));
  spin->setMinimumHeight(32);
  panel->add(spin);
  panel->action(
      "更新搜索范围", [this, id, spin] { nearby(id, spin->value()); }, true);
  auto hits = manager.nearby(id, radius);
  panel->section(QString("半径内有 %1 项资源").arg(hits.size()));
  for (auto item : hits) {
    auto u = manager.find(item.id);
    map->highlighted.insert(u->id);
    panel->action(u->name + "    " + kmText(item.km),
                  [this, key = u->id] { select(key, true); });
    panel->note(u->rescue.resourceId + "   " + u->typeName() + "   " +
                u->status() + "\n" + u->rescue.services);
  }
  panel->note("距离按查询时刻的目标位置计算，未评估任务可用性。");
  auto ids = map->highlighted;
  ids.insert(id);
  frameTargets(ids);
}
void Situation::history(QString id) {
  auto t = manager.find(id);
  if (!t || t->fixed())
    return;
  id = t->id;
  map->following.clear();
  resetMode();
  page = Page::Track;
  map->selected = current = id;
  map->trails.insert(id);
  updatePrompt();
  panel->start("历史航迹", t->name + "   " + QString::number(t->track.size()) +
                               " 个采样点");
  panel->actions(
      "返回属性", [this, id] { select(id); }, "更新列表",
      [this, id] { history(id); });
  panel->note("时间为 UTC，单击采样点可定位。模拟时约每 30 秒记录一次。");
  auto list = new QListWidget;
  list->setMinimumHeight(230);
  list->setVerticalScrollMode(QListWidget::ScrollPerPixel);
  panel->add(list, 1);
  for (auto it = t->track.crbegin(); it != t->track.crend(); ++it) {
    auto item = new QListWidgetItem(
        when(it->utcMs) + "   " + positionText(it->ll, 3), list);
    item->setData(Qt::UserRole, it->ll);
  }
  connect(list, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
    auto p = item->data(Qt::UserRole).toPointF();
    map->following.clear();
    map->probe = p;
    changePosition(p, 64);
    updatePrompt();
  });
  if (!t->track.isEmpty()) {
    double len = 0;
    for (int i = 1; i < t->track.size(); ++i)
      len += distanceKm(t->track[i - 1].ll, t->track[i].ll);
    if (t->track.size() >= 2) {
      double zoom = (map->isWorld() ? 8000. : 2300.) / std::max(1., len);
      changePosition(t->track[t->track.size() / 2].ll,
                     std::clamp(zoom, 1., 400.));
    }
    panel->row("采样段总长", kmText(len));
  }
  map->redrawSymbols();
}
} // namespace borelis
