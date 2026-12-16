#include "widget.h"
#include <QApplication>
#include <QMouseEvent>
#include <QPainter>

namespace {
class Overlay final : public QWidget {
public:
  std::function<void(QPainter &)> draw;
  explicit Overlay(QWidget *parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    setStyleSheet("background: transparent");
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    draw(p);
  }
};
constexpr double tau = 6.283185307179586;
Chart baseChart(bool world, const Projection &proj) {
  Chart c;
  double w = world ? 180 : proj.coverage, h = world ? 90 : w;
  c[Sea].points = {{-w, -h}, {w, -h}, {w, h}, {-w, h}};
  c[Sea].indices = {0, 1, 2, 2, 3, 0};
  if (world) {
    for (int i = 0; i < 4; i++)
      c[Frame].line(c[Sea].points[i], c[Sea].points[(i + 1) % 4]);
    for (int i = -75; i < 90; i += 15)
      c[Grid].line({-w, double(i)}, {w, double(i)});
    for (int i = -165; i < 180; i += 15)
      c[Grid].line({double(i), -h}, {double(i), h});
  } else {
    for (int i = -180; i < 180; i += 5) {
      auto p = proj.polar({double(i), polarSouth});
      c[i % 15   ? GridFine
        : i % 30 ? GridMedium
                 : Grid]
          .line({0, 0}, {p.x(), p.y()});
    }
    for (double lat = polarSouth; lat < 90; ++lat) {
      double r = -proj.polar({-45, lat}).y();
      auto pt = [&](int j) {
        return Point{r * cos(tau * j / 4096), r * sin(tau * j / 4096)};
      };
      for (int j = 0; j < 4096; ++j)
        c[int(lat) % 5 ? GridFine : Grid].line(pt(j), pt(j + 1));
    }
  }
  return c;
}
QString angle(double v, bool lon, int decimals = 0) {
  if (std::abs(v) < .000005)
    v = 0;
  QString suffix = v == 0 || abs(v) == 180 ? ""
                   : lon                   ? (v > 0 ? "E" : "W")
                                           : (v > 0 ? "N" : "S");
  return QString::number(abs(v), 'f', decimals) + "°" + suffix;
}
} // namespace
BorelisMapWidget::BorelisMapWidget(QWidget *p) : QOpenGLWidget(p) {
  auto overlay = new Overlay(this);
  overlay->draw = [this](QPainter &p) {
    p.save();
    drawLabels(p);
    p.restore();
    paintSymbols(p);
  };
  labels = overlay;
  setMouseTracking(true);
  setCursor(Qt::CrossCursor);
  setMinimumSize(260, 260);
}
BorelisMapWidget::~BorelisMapWidget() { release(); }
void BorelisMapWidget::release() {
  if (!context())
    return;
  disconnect(context(), nullptr, this, nullptr);
  makeCurrent();
  for (auto &view : buffers)
    for (auto &b : view)
      if (b.vao) {
        glDeleteVertexArrays(1, &b.vao);
        glDeleteBuffers(1, &b.vbo);
        glDeleteBuffers(1, &b.ebo);
        b = {};
      }
  shader.reset();
  ready = false;
  iceDirty = true;
  dirty = true;
  doneCurrent();
}
void BorelisMapWidget::setData(MapData v) {
  if (v && v->error.isEmpty() && data != v) {
    data = v;
    dirty = true;
    labels->update();
    update();
  }
}
void BorelisMapWidget::setWorld(bool value) {
  if (world == value)
    return;
  cancelDrag();
  world = value;
  frameRect = {};
  lensRadius = 0;
  full = false;
  refreshView();
}
void BorelisMapWidget::refreshView() {
  locate(mapFromGlobal(QCursor::pos()));
  labels->update();
  update();
  if (viewChanged)
    viewChanged();
}
QRectF BorelisMapWidget::chartFrame() const {
  return frameRect.isEmpty() ? Camera::defaultFrame(size(), half()) : frameRect;
}
// Keep the camera's scale independent from the animated clipping aperture.
QRectF BorelisMapWidget::cameraFrame() const {
  auto frame = chartFrame();
  if (world || !lensRadius)
    return frame;
  auto d = QPointF(lensRadius, lensRadius);
  return {frame.center() - d, frame.center() + d};
}
Camera BorelisMapWidget::displayCamera() const {
  auto cam = camera();
  if (!world)
    cam.rotate(polarRotation);
  return cam;
}
bool BorelisMapWidget::expandedPolar() const {
  if (world)
    return false;
  const auto &cam = cameras[0];
  // Keep a center reached by zooming into the expanded margin, even on
  // return to the fixed bezel. Ordinary overview navigation is unchanged.
  return lensRadius > 0 || std::hypot(cam.center.x(), cam.center.y()) >
                               proj.radius * (1. - 1. / cam.zoom + 1.e-9);
}
QPointF BorelisMapWidget::panLimits() const {
  return expandedPolar() ? QPointF(proj.coverage, proj.coverage) : half();
}
void BorelisMapWidget::setChartFrame(QRectF frame, double ringWidth,
                                     double scaleRadius, bool fillWindow) {
  if (frameRect == frame && ring == ringWidth && lensRadius == scaleRadius &&
      full == fillWindow)
    return;
  frameRect = frame;
  ring = ringWidth;
  lensRadius = scaleRadius;
  full = fillWindow;
  labels->update();
  update();
}
bool BorelisMapWidget::containsChart(QPointF pos) const {
  auto frame = chartFrame();
  if (!QRectF(rect()).contains(pos) || !frame.contains(pos))
    return false;
  return full || world ||
         QLineF(pos, frame.center()).length() <= frame.width() * .5;
}
bool BorelisMapWidget::onRing(QPointF pos) const {
  if (world || !ring)
    return false;
  auto frame = chartFrame();
  double d = QLineF(pos, frame.center()).length() - frame.width() * .5;
  return d > 0 && d <= ring;
}
void BorelisMapWidget::rotateBy(double degrees) {
  if (world || !std::isfinite(degrees) || !degrees)
    return;
  cameras[0].rotate(degrees);
  refreshView();
}
void BorelisMapWidget::zoomAt(double factor, QPointF pixel) {
  if (!containsChart(pixel) || !std::isfinite(factor) || factor <= 0)
    return;
  auto &cam = cameras[world];
  auto anchor = displayCamera().map(pixel, cameraFrame(), half());
  double old = cam.zoom;
  cam.magnify(factor, anchor, panLimits(), world);
  if (cam.zoom != old)
    refreshView();
}
QPointF BorelisMapWidget::half() const {
  return world ? QPointF(180, 90) : QPointF(proj.radius, proj.radius);
}
bool BorelisMapWidget::inside(QPointF p) const {
  return world ? (abs(p.x()) <= 180 && abs(p.y()) <= 90)
               : std::hypot(p.x(), p.y()) <=
                     (expandedPolar() ? proj.coverage : proj.radius) *
                         (1 + 1.e-10);
}
QPointF BorelisMapWidget::screenPoint(QPointF ll) const {
  auto p = world ? QPointF(ll.x() - meridian, ll.y()) : proj.polar(ll);
  return displayCamera().screen(p, cameraFrame(), half());
}
std::optional<QPointF> BorelisMapWidget::coordinates(QPointF pos) const {
  auto p = displayCamera().map(pos, cameraFrame(), half());
  if (!containsChart(pos) || !inside(p))
    return std::nullopt;
  if (world)
    return QPointF(std::remainder(p.x() + meridian, 360.), p.y());
  return proj.geographic(p);
}
QPainterPath BorelisMapWidget::chartClip() const {
  QPainterPath path;
  // Camera::limit ensures the entire frame is within the projection domain.
  if (full)
    path.addRect(QRectF(rect()));
  else if (world)
    path.addRect(chartFrame());
  else
    path.addEllipse(chartFrame());
  return path;
}
void BorelisMapWidget::focus(QPointF ll, double zoom) {
  if (!inDomain(ll) || !std::isfinite(zoom))
    return;
  auto limits = panLimits();
  auto &cam = cameras[world];
  cam.zoom = std::clamp(zoom, 1., Camera::maxZoom);
  cam.center = world ? QPointF(ll.x() - meridian, ll.y()) : proj.polar(ll);
  cam.limit(limits, world);
  refreshView();
}
void BorelisMapWidget::fit(const QList<QPointF> &positions,
                           double maxViewZoom) {
  if (positions.isEmpty())
    return;
  if (positions.size() == 1) {
    focus(positions.first(), world ? 32. : 7.);
    return;
  }
  QPointF lo = half(), hi = -half();
  QList<QPointF> plane;
  for (auto ll : positions) {
    if (!inDomain(ll))
      return;
    auto p = world ? QPointF(ll.x() - meridian, ll.y()) : proj.polar(ll);
    plane << p;
    lo.setX(std::min(lo.x(), p.x()));
    lo.setY(std::min(lo.y(), p.y()));
    hi.setX(std::max(hi.x(), p.x()));
    hi.setY(std::max(hi.y(), p.y()));
  }
  // Constrain the center at each trial zoom. A rectangular bounding box by
  // itself can put selected outer points beyond the rim of a circular chart.
  auto h = half();
  auto limits = panLimits();
  auto &cam = cameras[world];
  double low = 1., high = std::clamp(maxViewZoom, 1., Camera::maxZoom);
  for (int i = 0; i < 24; ++i) {
    Camera trial{(lo + hi) * .5, (low + high) * .5, cam.rotation};
    trial.limit(limits, world);
    bool visible = std::all_of(plane.cbegin(), plane.cend(), [&](QPointF p) {
      auto d = (p - trial.center) * trial.zoom;
      return world ? std::abs(d.x()) <= h.x() * .83 &&
                         std::abs(d.y()) <= h.y() * .83
                   : std::hypot(d.x(), d.y()) <= h.x() * .83;
    });
    (visible ? low : high) = trial.zoom;
  }
  cam.center = (lo + hi) * .5;
  cam.zoom = low;
  cam.limit(limits, world);
  refreshView();
}
void BorelisMapWidget::upload(Buffer &b, const Mesh &m) {
  if (!b.vao) {
    glGenVertexArrays(1, &b.vao);
    glGenBuffers(1, &b.vbo);
    glGenBuffers(1, &b.ebo);
  }
  glBindVertexArray(b.vao);
  glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
  glBufferData(GL_ARRAY_BUFFER, m.points.size() * sizeof(Point),
               m.points.data(), GL_STATIC_DRAW);
  glEnableVertexAttribArray(0);
  glVertexAttribPointer(0, 2, GL_DOUBLE, GL_FALSE, sizeof(Point), nullptr);
  glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, b.ebo);
  glBufferData(GL_ELEMENT_ARRAY_BUFFER, m.indices.size() * sizeof(unsigned),
               m.indices.data(), GL_STATIC_DRAW);
  b.count = GLsizei(m.indices.empty() ? m.points.size() : m.indices.size());
  glBindVertexArray(0);
}
void BorelisMapWidget::initializeGL() {
  connect(context(), &QOpenGLContext::aboutToBeDestroyed, this,
          &BorelisMapWidget::release, Qt::DirectConnection);
  if (!initializeOpenGLFunctions()) {
    failure = "需要 OpenGL 3.3 Core，请检查显卡驱动";
    return;
  }
  renderer = QString::fromLatin1((const char *)glGetString(GL_RENDERER)) +
             " / " + QString::fromLatin1((const char *)glGetString(GL_VERSION));
  shader = std::make_unique<QOpenGLShaderProgram>();
  if (!shader->addShaderFromSourceCode(QOpenGLShader::Vertex,
                                       R"(#version 330 core
 layout(location=0) in vec2 position;
 uniform vec2 center, basis, halfFrame, windowSize, origin;
 uniform float radius, scale;
 out vec2 unitPos, framePos;
 void main(){
   vec2 d = position-center;
   vec2 px = vec2(dot(d,basis),d.y*basis.x-d.x*basis.y)*scale;
   unitPos = position/radius;
   framePos = px/halfFrame;
   gl_Position = vec4((origin+px)*2.0/windowSize-1.0,0,1);
 }
 )") ||
      !shader->addShaderFromSourceCode(QOpenGLShader::Fragment,
                                       R"(#version 330 core
 in vec2 unitPos, framePos;
 uniform bool clipCircle;
 uniform int material;
 uniform vec2 halfFrame;
 uniform float hatch;
 uniform vec4 tint;
 out vec4 frag;
 void main(){
   if(clipCircle) {
     if(dot(unitPos,unitPos)>1.000001 || dot(framePos,framePos)>1.0)discard;
   } else if(any(greaterThan(abs(framePos),vec2(1.000001))))discard;
   frag=tint;
   if(material==1) {
     float y = framePos.y;
     frag.rgb = mix(tint.rgb, y>0.0 ? vec3(19,50,70)/255.0 : vec3(15,43,58)/255.0,abs(y));
   } else if(material==2) {
     vec2 v = framePos*halfFrame;
     float stripe = abs(fract((v.x+v.y)/hatch)-0.5);
     frag.rgb = mix(tint.rgb,vec3(212,238,247)/255.0,0.17*(1.0-smoothstep(0.04,0.22,stripe)));
   }
 }
 )") ||
      !shader->link()) {
    failure = shader->log();
    return;
  }
  for (int v = 0; v < 2; v++) {
    auto c = baseChart(v, proj);
    for (auto l : {Sea, Grid, GridMedium, GridFine, Frame})
      upload(buffers[v][l], c[l]);
  }
  ready = true;
}
void BorelisMapWidget::paintGL() {
  if (!ready)
    return;

  glEnable(GL_MULTISAMPLE);
  if (dirty && data) {
    for (int v = 0; v < 2; v++)
      for (auto l : {Land, Coast})
        upload(buffers[v][l], data->views[v][l]);
    dirty = false;
    ++uploadCount;
  }
  if (iceDirty && ice) {
    for (int v = 0; v < 2; ++v)
      for (auto l : {Marginal, Pack, MarginalEdge, PackEdge})
        upload(buffers[v][l], ice->views[v][l]);
    iceDirty = false;
  }
  ++frames;
  auto cam = displayCamera();
  double scale = cam.scale(cameraFrame(), half());
  glViewport(0, 0, qRound(width() * devicePixelRatioF()),
             qRound(height() * devicePixelRatioF()));
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_SCISSOR_TEST);
  glClearColor(.055f, .067f, .07f, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  glEnable(GL_BLEND);
  glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                      GL_ONE_MINUS_SRC_ALPHA);
  shader->bind();
  shader->setUniformValue("center", QVector2D(cam.center));
  auto frame = chartFrame();
  shader->setUniformValue("basis", QVector2D(cam.basis()));
  shader->setUniformValue("scale", float(scale));
  shader->setUniformValue("halfFrame",
                          QVector2D(frame.width() * .5, frame.height() * .5));
  shader->setUniformValue(
      "origin", QVector2D(frame.center().x(), height() - frame.center().y()));
  shader->setUniformValue("windowSize", QVector2D(width(), height()));
  shader->setUniformValue("radius",
                          float(expandedPolar() ? proj.coverage : proj.radius));
  shader->setUniformValue("clipCircle", int(!world && !full));
  shader->setUniformValue("hatch", float(5 * symbolScale()));
  auto draw = [&](Layer layer, QColor tint, int material = 0) {
    const auto &b = buffers[world][layer];
    if (!b.count)
      return;
    shader->setUniformValue("material", material);
    shader->setUniformValue("tint", tint);
    glBindVertexArray(b.vao);
    if (layer <= Land)
      glDrawElements(GL_TRIANGLES, b.count, GL_UNSIGNED_INT, nullptr);
    else
      glDrawArrays(GL_LINES, 0, b.count);
  };
  draw(Sea, "#133b50", 1);
  if (hasIceLayer()) {
    draw(Marginal, "#36798a");
    draw(Pack, "#86abb9", 2);
    draw(MarginalEdge, "#72dbe0");
    draw(PackEdge, "#d5f3f4");
  }
  draw(Land, "#3a474e");
  draw(Coast, "#bbc9c5");
  if (grid) {
    auto ink = world ? QColor(192, 213, 223, 64) : QColor(23, 41, 52, 91);
    draw(Grid, ink);
    if (cam.zoom > 2)
      draw(GridMedium, ink);
    if (cam.zoom > 5)
      draw(GridFine, ink);
  }
  glBindVertexArray(0);
  shader->release();
  glDisable(GL_BLEND);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}
void BorelisMapWidget::drawLabels(QPainter &p) {
  const auto frame = chartFrame();
  auto path = chartClip();
  p.setClipPath(path);
  p.setRenderHint(QPainter::Antialiasing);
  p.setRenderHint(QPainter::TextAntialiasing);
  double u = symbolScale();
  QFont font;
  font.setFamilies({"Microsoft YaHei UI", "Noto Sans SC"});
  font.setStyleStrategy(QFont::NoSubpixelAntialias);
  auto label = [&](QPointF pos, QString text, double px, QColor col, bool bold,
                   bool badge = false) {
    if (!containsChart(pos))
      return;
    font.setPixelSize(qRound(px * u));
    font.setBold(bold);
    p.setFont(font);
    auto width = p.fontMetrics().horizontalAdvance(text) + 10;
    QRectF box(pos.x() - width * .5, pos.y() - (px * u + 7) * .5, width,
               px * u + 7);
    if (!path.contains(box))
      return;
    if (badge)
      p.fillRect(box, QColor(35, 56, 68, 173));
    else if (bold && names) {
      p.setPen(QColor(4, 26, 37, 143));
      for (QPoint offset : {QPoint(0, 1), QPoint(1, 0), QPoint(-1, 0)})
        p.drawText(box.translated(offset), Qt::AlignCenter, text);
    }
    p.setPen(col);
    p.drawText(box, Qt::AlignCenter, text);
  };
  if (!world) {
    auto pole = screenPoint({0, 90});
    if (grid) {
      for (int i = 85; i > polarLimit(); i -= 5) {
        auto pt = screenPoint({120, double(i)});
        if (QLineF(pt, pole).length() > 42 * u)
          label(pt, angle(i, false), 11, "#d4e4e8", true, true);
      }
    }
    if (containsChart(pole)) {
      p.setPen(QPen(QColor("#122630"), 1.2));
      p.drawLine(pole - QPointF(7, 0), pole + QPointF(7, 0));
      p.drawLine(pole - QPointF(0, 7), pole + QPointF(0, 7));
      p.setBrush(QColor("#152d39"));
      p.drawEllipse(pole, 2.4, 2.4);
      if (names)
        label(pole + QPointF(0, 18 * u), "北极点", 12, "#183341", false);
    }
  }
  if (names) {
    struct Place {
      double lon, lat;
      const char *name;
    };
    static const QList<Place> arctic{
        {-42, 73, "格 陵 兰 岛"}, {-109, 68, "加 拿 大"},
        {106, 65.5, "俄 罗 斯"},  {53, 72.3, "新地岛"},
        {84, 78.3, "喀 拉 海"},   {-129, 73.3, "波弗特海"},
        {130, 77, "拉普捷夫海"}};
    static const QList<Place> globe{
        {-111, 48, "北 美 洲"}, {-57, -15, "南 美 洲"}, {20, 7, "非 洲"},
        {89, 44, "亚 洲"},      {22, 51, "欧 洲"},      {136, -26, "大 洋 洲"},
        {-10, -81, "南 极 洲"}, {161, 13, "太 平 洋"},  {-37, 21, "大 西 洋"},
        {79, -22, "印 度 洋"}};
    for (auto place : world ? globe : arctic)
      label(screenPoint({place.lon, place.lat}), QString::fromUtf8(place.name),
            world ? 16 : 15, "#d9e6e9", true);
  }
  if (!world && !full) {
    QRadialGradient shade(frame.center(), frame.width() * .5);
    shade.setColorAt(.76, QColor(11, 27, 38, 0));
    shade.setColorAt(.966, QColor(4, 13, 25, 20));
    shade.setColorAt(1, QColor(1, 8, 17, 112));
    p.fillRect(frame, shade);
  }
}
void BorelisMapWidget::locate(QPointF pos) {
  if (!report)
    return;
  auto p = displayCamera().map(pos, cameraFrame(), half());
  if (!containsChart(pos) || !inside(p)) {
    report({});
    return;
  }
  if (!world &&
      std::hypot(p.x(), p.y()) * camera().scale(cameraFrame(), half()) < .5) {
    report("北极点 · 90°N");
    return;
  }
  auto ll = world ? QPointF(std::remainder(p.x() + meridian, 360.), p.y())
                  : proj.geographic(p);
  report(angle(ll.x(), true, 5) + "     " + angle(ll.y(), false, 5));
}
void BorelisMapWidget::mousePressEvent(QMouseEvent *e) {
  if (e->button() != Qt::LeftButton)
    return;
  last = e->position();
  dragging = onRing(last) || containsChart(last);
  spinning = !world && (onRing(last) || camera().zoom == 1 ||
                        e->modifiers().testFlag(Qt::ShiftModifier));
  if (dragging)
    setCursor(Qt::ClosedHandCursor);
}
void BorelisMapWidget::cancelDrag() {
  dragging = spinning = false;
  setCursor(Qt::CrossCursor);
}
void BorelisMapWidget::mouseReleaseEvent(QMouseEvent *e) {
  if (e->button() == Qt::LeftButton)
    cancelDrag();
}
void BorelisMapWidget::leaveEvent(QEvent *) {
  if (report)
    report({});
}
void BorelisMapWidget::mouseMoveEvent(QMouseEvent *e) {
  auto &cam = cameras[world];
  auto pos = e->position();
  if (dragging) {
    auto frame = cameraFrame();
    if (spinning) {
      auto a = last - frame.center(), b = pos - frame.center();
      if (std::hypot(a.x(), a.y()) > 12 && std::hypot(b.x(), b.y()) > 12)
        cam.rotate(Camera::turnDelta(a, b));
    } else {
      auto limits = panLimits();
      cam.center +=
          displayCamera().transform(last - pos) / cam.scale(frame, half());
      cam.limit(limits, world);
    }
    last = pos;
    labels->update();
    update();
    if (viewChanged)
      viewChanged();
  }
  locate(pos);
}
void BorelisMapWidget::wheelEvent(QWheelEvent *e) {
  zoomAt(std::pow(1.2, e->angleDelta().y() / 120.), e->position());
}
