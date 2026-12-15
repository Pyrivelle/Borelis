#include "widget.h"
#include <QMessageBox>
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
  double w = world ? 180 : proj.radius, h = world ? 90 : w;
  c[Sea].points = {{-w, -h}, {w, -h}, {w, h}, {-w, h}};
  c[Sea].indices = {0, 1, 2, 2, 3, 0};
  if (world) {
    for (int i = 0; i < 4; i++)
      c[Frame].line(c[Sea].points[i], c[Sea].points[(i + 1) % 4]);
    for (int i = -75; i < 90; i += 15)
      c[Grid].line({-w, double(i)}, {w, double(i)});
    for (int i = -150; i < 180; i += 30)
      c[Grid].line({double(i), -h}, {double(i), h});
  } else {
    for (int i = -180; i < 180; i += 30) {
      auto p = proj.polar({double(i), rim});
      c[Grid].line({0, 0}, {p.x(), p.y()});
    }
    for (double lat = rim; lat < 90; lat += 5) {
      double r = -proj.polar({-45, lat}).y();
      auto pt = [&](int j) {
        return Point{r * cos(tau * j / 4096), r * sin(tau * j / 4096)};
      };
      for (int j = 0; j < 4096; ++j)
        c[lat == rim ? Frame : Grid].line(pt(j), pt(j + 1));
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
  world = value;
  dragging = false;
  locate(mapFromGlobal(QCursor::pos()));
  labels->update();
  update();
}
QPointF BorelisMapWidget::half() const {
  return world ? QPointF(180, 90) : QPointF(proj.radius, proj.radius);
}
bool BorelisMapWidget::inside(QPointF p) const {
  return world ? (abs(p.x()) <= 180 && abs(p.y()) <= 90)
               : std::hypot(p.x(), p.y()) <= proj.radius;
}
QPointF BorelisMapWidget::screenPoint(QPointF ll) const {
  auto p = world ? QPointF(ll.x() - meridian, ll.y()) : proj.polar(ll);
  return camera().screen(p, size(), half());
}
std::optional<QPointF> BorelisMapWidget::coordinates(QPointF pos) const {
  auto p = camera().map(pos, size(), half());
  if (!inside(p) || !rect().contains(pos.toPoint()))
    return std::nullopt;
  if (world)
    return QPointF(std::remainder(p.x() + meridian, 360.), p.y());
  return proj.geographic(p);
}
QPainterPath BorelisMapWidget::chartClip() const {
  QPainterPath path;
  auto h = half();
  auto a = camera().screen({-h.x(), h.y()}, size(), h),
       b = camera().screen({h.x(), -h.y()}, size(), h);
  if (world)
    path.addRect(QRectF(a, b));
  else
    path.addEllipse(QRectF(a, b));
  return path;
}
void BorelisMapWidget::focus(QPointF ll, double zoom) {
  if (!inDomain(ll) || !std::isfinite(zoom))
    return;
  zoom = std::clamp(zoom, 1., 512.);
  cameras[world] = {world ? QPointF(ll.x() - meridian, ll.y()) : proj.polar(ll),
                    zoom};
  cameras[world].limit(half(), world);
  locate(mapFromGlobal(QCursor::pos()));
  labels->update();
  update();
}
void BorelisMapWidget::fit(const QList<QPointF> &positions) {
  if (positions.isEmpty())
    return;
  if (positions.size() == 1) {
    focus(positions.first(), world ? 32. : 7.);
    return;
  }
  QPointF lo = half(), hi = -half();
  for (auto ll : positions) {
    if (!inDomain(ll))
      return;
    auto p = world ? QPointF(ll.x() - meridian, ll.y()) : proj.polar(ll);
    lo.setX(std::min(lo.x(), p.x()));
    lo.setY(std::min(lo.y(), p.y()));
    hi.setX(std::max(hi.x(), p.x()));
    hi.setY(std::max(hi.y(), p.y()));
  }
  auto span = (hi - lo) * Camera{}.scale(size(), half());
  auto zoom = std::min(width() * .73 / std::max(1., span.x()),
                       height() * .73 / std::max(1., span.y()));
  auto center = (hi + lo) / 2;
  if (world && zoom < 1.)
    reset();
  else
    focus(world ? QPointF(center.x() + meridian, center.y())
                : proj.geographic(center),
          std::min(zoom, 256.));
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
 uniform vec2 center,scale;
 uniform float radius;
 out vec2 unitPos;
 void main(){unitPos=position/radius;gl_Position=vec4((position-center)*scale,0,1);}
 )") ||
      !shader->addShaderFromSourceCode(QOpenGLShader::Fragment,
                                       R"(#version 330 core
 in vec2 unitPos;
 uniform bool clipCircle;
 uniform vec4 tint;
 out vec4 frag;
 void main(){if(clipCircle && dot(unitPos,unitPos)>1.0)discard;frag=tint;}
 )") ||
      !shader->link()) {
    failure = shader->log();
    return;
  }
  for (int v = 0; v < 2; v++) {
    auto c = baseChart(v, proj);
    for (auto l : {Sea, Grid, Frame})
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
      for (auto l : {Marginal, Pack})
        upload(buffers[v][l], ice->views[v][l]);
    iceDirty = false;
  }
  ++frames;
  auto cam = camera();
  double scale = cam.scale(size(), half());
  glViewport(0, 0, qRound(width() * devicePixelRatioF()),
             qRound(height() * devicePixelRatioF()));
  glDisable(GL_DEPTH_TEST);
  glDisable(GL_CULL_FACE);
  glDisable(GL_SCISSOR_TEST);
  glClearColor(1, 1, 1, 1);
  glClear(GL_COLOR_BUFFER_BIT);
  glEnable(GL_BLEND);
  glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
  shader->bind();
  shader->setUniformValue("center", QVector2D(cam.center));
  shader->setUniformValue("scale",
                          QVector2D(2 * scale / width(), 2 * scale / height()));
  shader->setUniformValue("radius", float(proj.radius));
  const QColor colors[Count] = {
      QColor("#bde5f7"), // Sea
      QColor("#65c9cf"), // Marginal ice
      QColor("#f8fcff"), // Pack ice
      QColor("#f6e3a1"), // Land
      QColor(Qt::black), // Grid
      QColor("#665b3b"), // Coast
      QColor("#364650")  // Frame
  };
  for (int i = 0; i < Count; i++) {
    auto b = buffers[world][i];
    if ((i == Marginal || i == Pack) && (!ice || !iceVisible))
      continue;
    if (!b.count || (i == Grid && !grid))
      continue;
    shader->setUniformValue("clipCircle", int(!world && i != Frame));
    shader->setUniformValue("tint", colors[i]);
    glBindVertexArray(b.vao);
    if (i <= Land)
      glDrawElements(GL_TRIANGLES, b.count, GL_UNSIGNED_INT, nullptr);
    else
      glDrawArrays(GL_LINES, 0, b.count);
  }
  glBindVertexArray(0);
  shader->release();
  glDisable(GL_BLEND);
  glBindBuffer(GL_ARRAY_BUFFER, 0);
}
void BorelisMapWidget::drawLabels(QPainter &p) {
  auto cam = camera();
  double scale = cam.scale(size(), half());
  if (!grid)
    return;
  p.setPen(Qt::black);
  QFont font("Segoe UI");
  font.setPixelSize(12);
  p.setFont(font);
  auto label = [&](QPointF pt, QString text) {
    if (pt.x() < 18 || pt.x() > width() - 18 || pt.y() < 7 ||
        pt.y() > height() - 7)
      return;
    p.drawText(QRectF(pt - QPointF(26, 9), QSizeF(52, 18)), Qt::AlignCenter,
               text);
  };
  auto screen = [&](QPointF pt) { return cam.screen(pt, size(), half()); };
  for (int i = -180; i < (world ? 181 : 180); i += 30) {
    if (world)
      label(screen({double(i), -90}) + QPointF(0, 14), angle(i, true));
    else
      label(screen(proj.polar({double(i), rim}) *
                   (1 + 23 / (proj.radius * scale))),
            angle(i, true));
  }
  if (!world) {
    for (int i = 85; i > rim; i -= 5)
      label(screen(proj.polar({165, double(i)})) + QPointF(0, -10),
            angle(i, false));
  }
  if (world)
    for (int i = -75; i <= 75; i += 15)
      label(screen({-180, double(i)}) - QPointF(24, 0), angle(i, false));
}
void BorelisMapWidget::locate(QPointF pos) {
  if (!report)
    return;
  auto p = camera().map(pos, size(), half());
  if (!inside(p) || !rect().contains(pos.toPoint())) {
    report({});
    return;
  }
  if (!world &&
      std::hypot(p.x(), p.y()) * camera().scale(size(), half()) < .5) {
    report("北极点 · 90°N");
    return;
  }
  auto ll = world ? QPointF(std::remainder(p.x() + meridian, 360.), p.y())
                  : proj.geographic(p);
  report(angle(ll.x(), true, 5) + "     " + angle(ll.y(), false, 5));
}
void BorelisMapWidget::mousePressEvent(QMouseEvent *e) {
  if (e->button() == Qt::LeftButton) {
    last = e->position();
    dragging = true;
    setCursor(Qt::ClosedHandCursor);
  }
}
void BorelisMapWidget::mouseReleaseEvent(QMouseEvent *e) {
  if (e->button() == Qt::LeftButton) {
    dragging = false;
    setCursor(Qt::CrossCursor);
  }
}
void BorelisMapWidget::leaveEvent(QEvent *) {
  if (report)
    report({});
}
void BorelisMapWidget::mouseMoveEvent(QMouseEvent *e) {
  auto &cam = cameras[world];
  auto pos = e->position();
  if (dragging) {
    cam.center += cam.map(last, size(), half()) - cam.map(pos, size(), half());
    cam.limit(half(), world);
    last = pos;
    labels->update();
    update();
  }
  locate(pos);
}
void BorelisMapWidget::wheelEvent(QWheelEvent *e) {
  auto &cam = cameras[world];
  auto pos = e->position();
  auto anchor = cam.map(pos, size(), half());
  cam.magnify(pow(1.2, e->angleDelta().y() / 120.),
              inside(anchor) ? anchor : cam.center, half(), world);
  locate(pos);
  labels->update();
  update();
}
