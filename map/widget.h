#pragma once
#include "data.h"
#include <QOpenGLFunctions_3_3_Core>
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <QPainterPath>
#include <optional>

class BorelisMapWidget : public QOpenGLWidget,
                         protected QOpenGLFunctions_3_3_Core {
public:
  explicit BorelisMapWidget(QWidget *parent = nullptr);
  ~BorelisMapWidget() override;
  void setData(MapData value);
  void setIce(MapData value) {
    ice = value;
    iceDirty = true;
    redrawSymbols();
    update();
  }
  void showIce(bool visible) {
    iceVisible = visible;
    redrawSymbols();
    update();
  }
  bool isWorld() const { return world; }
  bool hasIceLayer() const { return iceVisible && bool(ice); }
  MapData iceData() const { return ice; }
  MapData landData() const { return data; }
  QPointF screenPoint(QPointF ll) const;
  std::optional<QPointF> coordinates(QPointF pos) const;
  double polarLimit() const { return expandedPolar() ? polarSouth : rim; }
  bool inDomain(QPointF ll) const { return world || ll.y() >= polarLimit(); }
  QPainterPath chartClip() const;
  QRectF chartFrame() const;
  void setChartFrame(QRectF frame, double ringWidth = 0, double scaleRadius = 0,
                     bool fillWindow = false);
  bool fullChart() const { return full; }
  bool containsChart(QPointF pos) const;
  bool onRing(QPointF pos) const;
  bool rotating() const { return dragging && spinning; }
  void rotateBy(double degrees);
  void zoomAt(double factor, QPointF pixel);
  bool gridVisible() const { return grid; }
  bool namesVisible() const { return names; }
  void setNames(bool value) {
    names = value;
    redrawSymbols();
  }
  double symbolScale() const {
    return std::clamp(std::min(width() / 1320., height() / 960.), .76, 1.6);
  }
  bool iceEnabled() const { return iceVisible; }
  std::function<void()> viewChanged;
  void redrawSymbols() { labels->update(); }
  void setWorld(bool value);
  void setGrid(bool value) {
    grid = value;
    labels->update();
    update();
  }
  void reset() {
    cameras[world] = {};
    refreshView();
  }
  Camera camera() const { return cameras[world]; }
  void focus(QPointF lonLat, double zoom);
  void fit(const QList<QPointF> &lonLat, double maxViewZoom = 256.);
  unsigned frames = 0;
  int uploads() const { return uploadCount; }
  std::function<void(QString)> report;
  QString failure, renderer;
  void synchronize() {
    makeCurrent();
    glFinish();
    doneCurrent();
  }

protected:
  virtual void paintSymbols(QPainter &) {}
  void initializeGL() override;
  void paintGL() override;
  void mouseMoveEvent(QMouseEvent *) override;
  void mousePressEvent(QMouseEvent *) override;
  void mouseReleaseEvent(QMouseEvent *) override;
  void wheelEvent(QWheelEvent *) override;
  void leaveEvent(QEvent *) override;
  void cancelDrag();

private:
  QWidget *labels;
  void drawLabels(QPainter &);
  void resizeGL(int, int) override {
    labels->setGeometry(rect());
    locate(mapFromGlobal(QCursor::pos()));
  }
  Projection proj;
  MapData data, ice;
  bool iceVisible = true, iceDirty = true;
  Camera cameras[2];
  QRectF frameRect;
  QRectF cameraFrame() const;
  bool expandedPolar() const;
  QPointF panLimits() const;
  Camera displayCamera() const;
  double lensRadius = 0;
  bool full = false;
  double ring = 0;
  bool spinning = false;
  bool grid = true, names = true, world = false, dirty = true, dragging = false,
       ready = false;
  QPointF last;
  int uploadCount = 0;
  struct Buffer {
    GLuint vao = 0, vbo = 0, ebo = 0;
    GLsizei count = 0;
  };
  Buffer buffers[2][Count];
  std::unique_ptr<QOpenGLShaderProgram> shader;
  QPointF half() const;
  void refreshView();
  bool inside(QPointF p) const;
  void locate(QPointF pos);
  void release();
  void upload(Buffer &, const Mesh &);
};
