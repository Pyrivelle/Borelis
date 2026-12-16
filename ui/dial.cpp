#include "dial.h"
#include <cmath>

namespace borelis {
using art::Glyph;
using C = Command;
const std::array<ButtonSpec, 7> categories = {
    {{C::All, Glyph::List, "目标列表"},
     {C::Distress, Glyph::Alarm, "遇险目标"},
     {C::Resources, Glyph::Rescue, "救援力量"},
     {C::Stations, Glyph::Station, "岸基站点"},
     {C::Ships, Glyph::Boat, "船舶名单"},
     {C::Aircraft, Glyph::Plane, "航空力量"},
     {C::Participants, Glyph::Roster, "推演名单"}}};
const std::array<ButtonSpec, 16> tools = {
    {{C::Own, Glyph::Boat, "本船定位"},
     {C::Reset, Glyph::Reset, "视图复位"},
     {C::Ice, Glyph::Ice, "冰情查询"},
     {C::Measure, Glyph::Ruler, "两点测距"},
     {C::IceLayer, Glyph::Layers, "海冰图层"},
     {C::Grid, Glyph::Grid, "经纬网"},
     {C::Names, Glyph::Names, "地名标注"},
     {C::Symbols, Glyph::Symbol, "目标符号"},
     {C::Coordinates, Glyph::Cross, "坐标拾取"},
     {C::Clear, Glyph::Clear, "清除标记"},
     {C::Route, Glyph::Route, "航线分析"},
     {C::Area, Glyph::Area, "范围统计"},
     {C::History, Glyph::Clock, "历史冰情"},
     {C::Paste, Glyph::Import, "粘贴 JSON"},
     {C::Data, Glyph::Data, "地图数据"},
     {C::More, Glyph::Options, "更多工具"}}};
int indexOf(Command category) {
  for (int i = 0; i < int(categories.size()); i++)
    if (categories[i].key == category)
      return i;
  return -1;
}
ButtonSpec spec(Command key) {
  if (int i = indexOf(key); i >= 0)
    return categories.at(i);
  if (key >= C::Own && key <= C::More)
    return tools.at(int(key) - int(C::Own));
  switch (key) {
  case C::Task:
    return {key, Glyph::Plan, "当前任务"};
  case C::Checklist:
    return {key, Glyph::Plan, "辅助决策"};
  case C::Progress:
    return {key, Glyph::Clock, "救援进展"};
  case C::Supplement:
    return {key, Glyph::Write, "补充险情"};
  case C::AlarmStatus:
    return {key, Glyph::Sos, "报警进度"};
  default:
    return {key, Glyph::List, ""};
  }
}
QList<Command> DialState::leftMenu() const {
  if (alarm)
    return {C::Checklist, C::Stations, C::Resources, C::Progress,    C::All,
            C::Distress,  C::Ships,    C::Aircraft,  C::Participants};
  QList<Command> list;
  if (task)
    list << C::Task;
  for (auto &item : categories)
    list << item.key;
  return list;
}
QList<Command> DialState::rightMenu() const {
  QList<Command> list;
  if (alarm)
    list << C::Supplement << C::Own;
  for (auto &item : tools)
    if (!alarm || item.key > C::Reset)
      list << item.key;
  if (alarm)
    list << C::Reset << C::AlarmStatus;
  return list;
}
int DialState::rows(ZoneUI zone) const {
  return zone == ZoneUI::Left ? int(leftMenu().size()) - 4
                              : int(rightMenu().size() / 2) - (card ? 3 : 4);
}
QRectF centered(double x, double y, double w, double h) {
  return {x - w * .5, y - h * .5, w, h};
}
static double mix(double a, double b, double f) { return a + (b - a) * f; }
Dial::Dial(QSize size, const DialState &s) : state(s) {
  scale = std::max(.01, std::min(size.width() / 1320., size.height() / 960.));
  w = size.width() / scale;
  h = size.height() / scale;
  x = w * .5;
  y = h * .5;
  r = std::min(400., x - 330);
  aperture = mix(r, std::hypot(x, y) + 3, s.focus);
  frameW = mix(std::min(x - 54, h - 160), std::max(x, 2 * y), s.focus);
  frameH = frameW * .5;
  frame = s.world ? centered(x, y, 2 * frameW, 2 * frameH)
                  : centered(x, y, 2 * aperture, 2 * aperture);
  if (s.focus < 1) {
    if (!s.leftSheet && (!s.world || s.leftPane))
      left();
    if (!s.rightSheet && (!s.world || s.rightPane))
      right();
  }
  controls();
}
QRectF Dial::toPixels(QRectF box) const {
  return QRectF(box.topLeft() * scale, box.size() * scale);
}
QPointF Dial::orbit(double radius, double deg) const {
  auto a = qDegreesToRadians(deg);
  return {x + radius * std::cos(a), y + radius * std::sin(a)};
}
const ButtonShape *Dial::button(Command key) const {
  for (auto it = buttons.crbegin(); it != buttons.crend(); ++it)
    if (it->key == key)
      return &*it;
  return nullptr;
}
const ButtonShape *Dial::hit(QPointF pixel) const {
  for (auto it = buttons.crbegin(); it != buttons.crend(); ++it)
    if (it->contains(pixel / scale))
      return &*it;
  return nullptr;
}
ZoneUI Dial::stripAt(QPointF pixel) const {
  auto p = pixel / scale;
  if (auto b = hit(pixel))
    return b->zone;
  if (state.focus > .2)
    return ZoneUI::Single;
  if (leftStrip.contains(p))
    return ZoneUI::Left;
  if (rightStrip.contains(p))
    return ZoneUI::Right;
  return ZoneUI::Single;
}
void Dial::arrow(C id, QPointF pos, bool enabled, double alpha) {
  if (alpha <= 0)
    return;
  auto box = centered(pos.x(), pos.y(), 118, 33);
  QPainterPath path;
  path.addRect(box);
  bool left = id == C::LeftUp || id == C::LeftDown;
  buttons.append(
      {id, box, path, left ? ZoneUI::Left : ZoneUI::Right, alpha, enabled});
}
void Dial::key(C id, QRectF box, double slope, double alpha) {
  if (alpha > 0)
    buttons.append({id, box, art::cut(box, slope), ZoneUI::Single, alpha});
}
void Dial::left() {
  const auto &s = state;
  auto menu = s.leftMenu();
  double f = s.focus, o = s.open, space = x - r - 56;
  double wide = std::min(space - 16, 314.), bw = std::min(219., space - 56);
  double ax = s.world ? wide / 2 + 20
                      : x - r - std::min(74., x - r - wide - 16) - wide / 2;
  double cx = s.world ? ax : x - r - std::min(116., x - r - bw - 32) - bw / 2;
  double shift = f * (r * .36 + 388);
  double arrowX = mix(cx, ax, o) - shift + (s.world ? 0 : 66);
  double arrowY = s.world ? 341 : mix(278, 341, o);
  // Place arrows outside the accordion while open so long category sets
  // remain reachable by mouse. World mode shares the exact same controls.
  double opacity = (1 - f) * (s.world ? 1 : 1 - o);
  arrow(C::LeftUp, {arrowX, y - arrowY}, s.leftRow > 0, opacity);
  arrow(C::LeftDown, {arrowX, y + arrowY}, s.leftRow < s.rows(ZoneUI::Left),
        opacity);
  double prior = 0;
  for (int i = 0; i < menu.size(); ++i) {
    double n = i - s.leftScroll, u = n - 1.5,
           weight = std::clamp(2.48 - std::abs(u), 0., 1.);
    double tx = mix(s.world ? ax : cx + 22 * u * u, ax, o) - shift;
    double ty = mix(y + u * 130, y - 306 + 27 + n * 65, o) + 350 * prior;
    prior += s.gaps[i];
    if (weight < .001)
      continue;
    double width = mix(s.world ? wide : bw, wide, o), height = mix(112, 54, o);
    auto box = centered(tx, ty, width, height);
    auto path = art::face(box, s.world ? 0 : u * (1 - o));
    buttons.append({menu[i], box, path, ZoneUI::Left, weight * (1 - f),
                    weight > .75 && f < .2});
    if (i == s.active && s.gaps[i] > .001) {
      drawer = {box.left() + 1, box.bottom() + 5, width - 2, 349 * s.gaps[i]};
    }
  }
  double reach = s.world ? wide + 35 : x - r - 49;
  leftStrip = {0, y - 360, reach, 720};
}
void Dial::right() {
  const auto &s = state;
  auto menu = s.rightMenu();
  double f = s.focus, bw = std::min(117., (x - r - 104) * .5), sx = bw + 13;
  double ax =
      s.world ? w - bw - 36
              : x + r + std::min(105., x - r - bw - sx - 32) + (bw + sx) / 2;
  double shift = 460 * f;
  double mx = ax + shift - (s.world ? 0 : 60);
  arrow(C::RightUp, {mx, y - 262}, s.rightRow > 0, 1 - f);
  arrow(C::RightDown, {mx, y + (s.card ? 126 : 262)},
        s.rightRow < s.rows(ZoneUI::Right), 1 - f);
  for (int i = 0; i < menu.size(); ++i) {
    if (s.card && i / 2 - s.rightScroll > 2.15)
      continue;
    double u = i / 2 - s.rightScroll - 1.5;
    double weight = std::clamp(2.48 - std::abs(u), 0., 1.);
    if (weight < .001)
      continue;
    double tx = ax - (s.world ? 0 : 21 * u * u) + (i % 2 - .5) * sx + shift;
    auto box = centered(tx, y + u * 119 - (s.card ? 12 : 0), bw, 102);
    buttons.append({menu[i], box, art::face(box, s.world ? 0 : -u),
                    ZoneUI::Right, weight * (1 - f), weight > .75 && f < .2});
  }
  double start = s.world ? w - 302 : x + r + 49;
  rightStrip = {start, y - 312, w - start, 624};
}
void Dial::controls() {
  auto f = state.focus;
  if (f < 1) {
    double top =
        state.world ? y - std::max(frameH + 47, 398.) : y - aperture - 44;
    double bottom = y + std::max(frameH + 32, 395.);
    key(C::Demo, {x - 158, top - 22, 74, 44}, 12, 1 - f);
    key(C::Play, {x - 95, top - 22, 195, 44}, 12, 1 - f);
    key(C::Rate, {x + 89, top - 22, 69, 44}, 12, 1 - f);
    if (state.world) {
      key(C::WorldList, centered(x - frameW + 77, top, 154, 44), 9, 1 - f);
      key(C::WorldTools, centered(x + frameW - 77, top, 154, 44), 9, 1 - f);
      key(C::Switch, centered(x + frameW - 86, bottom, 172, 44), 9, 1 - f);
      key(C::Reset, centered(x - frameW + 79, bottom, 158, 44), 9, 1 - f);
    } else {
      for (int sign : {-1, 1})
        key(sign > 0 ? C::Switch : C::Zero,
            centered(x + sign * (aperture * .7 + 20), y + aperture * .82 + 19,
                     200, 52),
            14, 1 - f);
    }
  }
  if (f > .5) {
    key(C::Overview, centered(96, 43, 143, 44), 9, 2 * f - 1);
    key(C::Switch, centered(w - 112, 43, 164, 44), 9, 2 * f - 1);
  }
}
} // namespace borelis
