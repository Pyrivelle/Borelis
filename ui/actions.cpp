#include "console.h"
#include "shipdeck.h"

namespace borelis {
using C = Command;
void Console::setPane(bool left, bool right) {
  transitions.state.leftPane = left;
  transitions.state.rightPane = right;
  relayout();
}
void Console::setWorld(bool value) {
  if (map->isWorld() == value)
    return;
  endPress();
  hot = C::None;
  ringAngle = qQNaN();
  searchPending = false;
  map->setFocus();
  map->cancelGesture();
  map->setWorld(value);
  transitions.projection(value);
  if (deck)
    deck->sync();
  scene.projectionChanged();
  relayout();
}
void Console::resetView() {
  scene.clearSelection();
  map->dismissNotice();
  map->reset();
  scene.projectionChanged();
  if (map->isWorld())
    setPane(false, false);
}
void Console::focusView(bool value) {
  if (focused() == value)
    return;
  searchPending = false;
  hot = C::None;
  endPress();
  map->setFocus();
  map->cancelGesture();
  transitions.setFocusView(value);
  relayout();
}
void Console::reveal(C key) {
  if (focused())
    focusView(false);
  if (map->isWorld())
    setPane(true, false);
  auto row = transitions.state.leftRow;
  int i = transitions.state.leftMenu().indexOf(key);
  if (i < row || i >= row + 4)
    transitions.scroll(ZoneUI::Left, std::max(0, i - 1));
  transitions.expand(i);
  relayout();
}
void Console::category(C key, bool search) {
  if (!search &&
      transitions.expanded() == transitions.state.leftMenu().indexOf(key) &&
      (!map->isWorld() || transitions.state.leftPane)) {
    scene.collapse();
    return;
  }
  bool reset = group != key || transitions.expanded() < 0;
  group = key;
  searchPending = search;
  scene.openList(reset ? QString("") : QString());
}
void Console::showList(QString query) {
  if (deck)
    deck->closeSide(true);
  if (query == "@") {
    group = C::Participants;
    query = QString("");
  } else if (!query.isEmpty())
    group = C::All;
  scene.panel->hide();
  targets->filter(group, query);
  targets->show();
  reveal(group);
}
void Console::showInspector() {
  if (deck)
    deck->closeSide(true);
  searchPending = false;
  if (scene.page == Page::Detail) {
    if (!targets->contains(group, scene.current) || transitions.expanded() < 0)
      group =
          targets->contains(C::Distress, scene.current) ? C::Distress : C::All;
  } else if (transitions.expanded() < 0)
    group = C::All;
  targets->hide();
  reveal(group);
}
void Console::closeDrawer() {
  searchPending = false;
  transitions.expand(-1);
  if (map->isWorld())
    setPane(false, false);
  relayout();
}
void Console::stepMenu(ZoneUI zone, int delta) {
  if (!delta)
    return;
  bool left = zone == ZoneUI::Left;
  if (left && transitions.expanded() >= 0) {
    scene.collapse();
    if (map->isWorld())
      setPane(true, false);
  }
  auto row = left ? transitions.state.leftRow : transitions.state.rightRow;
  transitions.scroll(zone, row + delta);
}
void Console::escape() {
  if (map->editingTool)
    scene.cancelTool();
  else if (focused())
    focusView(false);
  else if (deck && deck->back())
    return;
  else if (map->isWorld() && transitions.state.rightPane)
    setPane(false, false);
  else if (map->isWorld() && !transitions.state.leftPane)
    scene.clearSelection();
  else if (scene.page == Page::Detail)
    scene.openList();
  else if (scene.page == Page::Track || scene.page == Page::Nearby)
    scene.select(scene.current);
  else if (scene.page != Page::None || map->probe)
    scene.collapse();
  else if (map->isWorld() && transitions.state.leftPane)
    setPane(false, false);
  else
    scene.clearSelection();
  map->dismissNotice();
}
void Console::triggerTool(Tool tool) {
  if (map->editingTool && map->tool == tool)
    scene.cancelTool();
  else
    scene.beginTool(tool);
}
bool Console::isActive(C key) const {
  switch (key) {
  case C::IceLayer:
    return map->iceEnabled();
  case C::Grid:
    return map->gridVisible();
  case C::Names:
    return map->namesVisible();
  case C::Symbols:
    return map->showTargets;
  case C::Ice:
    return map->editingTool && map->tool == Tool::Ice;
  case C::Measure:
    return map->editingTool && map->tool == Tool::Measure;
  case C::Coordinates:
    return map->editingTool && map->tool == Tool::Coordinates;
  case C::Route:
    return map->editingTool && map->tool == Tool::Route;
  case C::Area:
    return map->editingTool && map->tool == Tool::Box;
  case C::History:
    return map->historicalIce;
  default:
    return false;
  }
}
void Console::activate(C key) {
  if (key == C::None)
    return;
  map->setFocus();
  map->cancelGesture();
  if (key != C::Cancel && !map->message().isEmpty() &&
      map->message() != map->prompt)
    map->dismissNotice();
  if (deck && deck->command(key))
    return;
  if (indexOf(key) >= 0) {
    category(key);
    return;
  }
  switch (key) {
  case C::LeftUp:
  case C::LeftDown:
    stepMenu(ZoneUI::Left, key == C::LeftUp ? -1 : 1);
    break;
  case C::RightUp:
  case C::RightDown:
    stepMenu(ZoneUI::Right, key == C::RightUp ? -1 : 1);
    break;
  case C::Grid:
    map->setGrid(!map->gridVisible());
    relayout();
    break;
  case C::IceLayer:
    map->showIce(!map->iceEnabled());
    relayout();
    break;
  case C::Names:
    map->setNames(!map->namesVisible());
    break;
  case C::Symbols:
    scene.setTargetsVisible(!map->showTargets);
    break;
  case C::Switch:
    setWorld(!map->isWorld());
    break;
  case C::Reset:
    resetView();
    break;
  case C::Zero:
    map->rotateBy(-map->camera().rotation);
    break;
  case C::Play:
    scene.setRunning(!scene.running());
    break;
  case C::Rate: {
    static const QList<int> speeds{1, 10, 60, 300, 600};
    scene.setSpeed(
        speeds[(speeds.indexOf(scene.multiplier) + 1) % speeds.size()]);
    break;
  }
  case C::Own:
    scene.locateOwn();
    break;
  case C::Measure:
    triggerTool(Tool::Measure);
    break;
  case C::Route:
    triggerTool(Tool::Route);
    break;
  case C::Area:
    triggerTool(Tool::Box);
    break;
  case C::Ice:
    triggerTool(Tool::Ice);
    break;
  case C::Coordinates:
    triggerTool(Tool::Coordinates);
    break;
  case C::Clear:
    scene.clearSelection();
    map->dismissNotice();
    break;
  case C::Cancel:
    if (map->message() != map->prompt)
      map->dismissNotice();
    else if (!map->following.isEmpty())
      scene.follow(map->following);
    else
      scene.clearSelection();
    break;
  case C::Latest:
    if (showLatest)
      showLatest();
    break;
  case C::History:
    if (scene.selectDate)
      scene.selectDate();
    break;
  case C::Paste:
    scene.jsonDialog();
    break;
  case C::More:
  case C::Data: {
    auto menu = key == C::More ? toolMenu : dataMenu;
    if (auto b = dial.button(key)) {
      auto pt = dial.toPixels(b->box).topLeft().toPoint();
      pt.rx() -= menu->sizeHint().width() + 6;
      menu->popup(mapToGlobal(pt));
    }
    break;
  }
  case C::Overview:
    focusView(false);
    break;
  case C::WorldList:
    deck->closeSide(true);
    if (transitions.state.leftPane)
      setPane(false, false);
    else if (scene.page != Page::None)
      setPane(true, false);
    else
      category(C::All);
    break;
  case C::WorldTools:
    deck->closeSide(false);
    setPane(false, !transitions.state.rightPane);
    break;
  default:
    break;
  }
  update();
}
QString Console::tooltip(C key) const {
  if (key == C::Demo)
    return "本地演练控制   D";
  if (key >= C::Task && key <= C::AlarmStatus)
    return QString::fromUtf8(spec(key).label);
  if (key == C::Play) {
    auto stamp = QDateTime::fromMSecsSinceEpoch(scene.manager.snapshot().utcMs,
                                                QTimeZone::UTC);
    return QString(scene.running() ? "暂停演练" : "启动演练") + "   " +
           stamp.toString(Qt::ISODate) +
           (map->scenario.isEmpty()
                ? "   全部动态目标"
                : QString("   %1 个推演目标").arg(map->scenario.size()));
  }
  if (key == C::Rate)
    return "切换演练倍速";
  if (key == C::Zero)
    return "仅恢复默认朝向，保留图心和缩放";
  if (key == C::IceLayer || key == C::Ice)
    return QString(key == C::Ice ? "单击海图查冰情" : "海冰图层") + "   " +
           map->iceSummary() +
           "\n青绿为边缘冰区（1–8 成），斜纹为密集冰区（8–10 成）\n" + iceText +
           "\n" + iceTip;
  if (key == C::Switch)
    return map->isWorld() ? "北极圆图   1" : "世界展开图   2";
  if (key == C::Cancel)
    return "取消操作或关闭提示";
  for (auto t : tools)
    if (t.key == key) {
      auto label = QString::fromUtf8(t.label);
      if (key >= C::IceLayer && key <= C::Symbols)
        label += isActive(key) ? " · 已开启" : " · 已关闭";
      return label;
    }
  return {};
}
} // namespace borelis
