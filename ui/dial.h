#pragma once
#include "art.h"
#include <array>

namespace borelis {
enum class Command {
  None,
  All,
  Distress,
  Resources,
  Stations,
  Ships,
  Aircraft,
  Participants,
  Own,
  Reset,
  Ice,
  Measure,
  IceLayer,
  Grid,
  Names,
  Symbols,
  Coordinates,
  Clear,
  Route,
  Area,
  History,
  Paste,
  Data,
  More,
  Play,
  Rate,
  Switch,
  Zero,
  Overview,
  WorldList,
  WorldTools,
  LeftUp,
  LeftDown,
  RightUp,
  RightDown,
  Cancel,
  Latest,
  Task,
  Checklist,
  Progress,
  Supplement,
  AlarmStatus,
  Demo
};
enum class ZoneUI { Single, Left, Right };
struct ButtonSpec {
  Command key;
  art::Glyph icon;
  const char *label;
};
extern const std::array<ButtonSpec, 7> categories;
extern const std::array<ButtonSpec, 16> tools;
int indexOf(Command category);
ButtonSpec spec(Command);
struct ButtonShape {
  Command key;
  QRectF box;
  QPainterPath path;
  ZoneUI zone = ZoneUI::Single;
  double opacity = 1;
  bool enabled = true;
  bool contains(QPointF point) const {
    return enabled && opacity > .5 && path.contains(point);
  }
};
struct DialState {
  bool world = false, leftPane = false, rightPane = false;
  bool alarm = false, task = false, leftSheet = false, rightSheet = false,
       card = false;
  QList<Command> leftMenu() const;
  QList<Command> rightMenu() const;
  int rows(ZoneUI) const;
  int active = -1, leftRow = 0, rightRow = 0;
  double focus = 0, open = 0, leftScroll = 0, rightScroll = 0;
  std::array<double, 9> gaps{};
};
// Geometry is specified in design units. Only toPixels() crosses into logical
// Qt pixels. QPainter and QOpenGLWidget take care of the device pixel ratio.
struct Dial {
  double scale = 1, w = 0, h = 0, x = 0, y = 0, r = 0, aperture = 0;
  double frameW = 0, frameH = 0;
  QRectF frame, drawer, leftStrip, rightStrip;
  QList<ButtonShape> buttons;
  DialState state;
  Dial() = default;
  Dial(QSize window, const DialState &);
  QRectF toPixels(QRectF box) const;
  QPointF orbit(double radius, double degrees) const;
  const ButtonShape *button(Command) const;
  const ButtonShape *hit(QPointF pixel) const;
  ZoneUI stripAt(QPointF pixel) const;
  void paintBackdrop(QPainter &, bool highlights) const;
  void paintBezel(QPainter &, double rotation, bool centered,
                  double pointer) const;
  void paintConnectors(QPainter &) const;

private:
  void left();
  void right();
  void controls();
  void key(Command, QRectF, double cut, double opacity = 1);
  void arrow(Command, QPointF, bool enabled, double opacity = 1);
};
QRectF centered(double x, double y, double w, double h);
} // namespace borelis
