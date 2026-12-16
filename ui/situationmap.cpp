#include "situationmap.h"
#include "geodesy.h"
#include <QApplication>
#include <QMouseEvent>
#include <QPainter>

namespace borelis {
namespace {
QFont uiFont(int size, bool bold = false) {
  QFont f;
  f.setFamilies({"Microsoft YaHei UI", "Noto Sans SC"});
  f.setStyleStrategy(QFont::NoSubpixelAntialias);
  f.setPixelSize(size);
  f.setWeight(bold ? QFont::DemiBold : QFont::Normal);
  return f;
}
QRectF around(QPointF p, double r) {
  return QRectF(p - QPointF(r, r), QSizeF(2 * r, 2 * r));
}
double norm(QPointF d) { return std::hypot(d.x(), d.y()); }
// Screen-space bins keep label tests local even for a large AIS feed.
class Placement {
  QHash<QPoint, QList<QRectF>> cells;
  static int bin(double x) { return int(std::floor(x / 48.)); }

public:
  bool available(const QRectF &box) const {
    for (int y = bin(box.top()); y <= bin(box.bottom()); ++y)
      for (int x = bin(box.left()); x <= bin(box.right()); ++x) {
        auto cell = cells.constFind({x, y});
        if (cell != cells.constEnd())
          for (const auto &r : *cell)
            if (box.intersects(r))
              return false;
      }
    return true;
  }
  void insert(const QRectF &box) {
    for (int y = bin(box.top()); y <= bin(box.bottom()); ++y)
      for (int x = bin(box.left()); x <= bin(box.right()); ++x)
        cells[{x, y}].append(box);
  }
};
void crosshair(QPainter &p, QPointF pt) {
  p.save();
  p.translate(pt);
  p.setBrush(Qt::NoBrush);
  for (QPen pen : {QPen(Qt::white, 4), QPen(QColor("#09598c"), 2)}) {
    p.setPen(pen);
    for (int i = 0; i < 4; i++) {
      p.drawPolyline(QPolygonF{{-16, -8}, {-16, -16}, {-8, -16}});
      p.rotate(90);
    }
  }
  p.restore();
}
} // namespace
SituationMap::SituationMap(QWidget *parent) : BorelisMapWidget(parent) {
  setFocusPolicy(Qt::StrongFocus);
  animations = !QCoreApplication::arguments().contains("--no-animations");
  clickDelay.setSingleShot(true);
  clickDelay.setTimerType(Qt::PreciseTimer);
  connect(&clickDelay, &QTimer::timeout, this, [this] {
    if (!pending)
      return;
    auto event = *pending;
    pending.reset();
    if (pick && !editingTool)
      pick(event);
  });
  hoverDelay.setSingleShot(true);
  hoverDelay.setInterval(260);
  connect(&hoverDelay, &QTimer::timeout, this, [this] { hover(); });
  pulse.start();
  alarmTimer.setInterval(85);
  connect(&alarmTimer, &QTimer::timeout, this, [this] {
    if (pulse.elapsed() >= 3400 || !isVisible() || !showTargets)
      alarmTimer.stop();
    redrawSymbols();
  });
  noticeTimer.setSingleShot(true);
  connect(&noticeTimer, &QTimer::timeout, this, [this] { dismissNotice(); });
}
void SituationMap::notify(QString message) {
  notice = message;
  noticeTimer.start(2500);
  if (promptChanged)
    promptChanged();
  redrawSymbols();
}
void SituationMap::dismissNotice() {
  noticeTimer.stop();
  notice.clear();
  if (promptChanged)
    promptChanged();
  redrawSymbols();
}
QString SituationMap::iceSummary() const {
  auto a = iceData();
  if (!a)
    return "暂无冰图";
  auto text = a->iceDate.toString(Qt::ISODate);
  if (historicalIce)
    text += " · 历史回看";
  else if (a->iceDate < QDate::currentDate())
    text += " · 非当日";
  return text;
}
void SituationMap::cancelGesture() {
  down = moved = ignoreRelease = false;
  clickDelay.stop();
  pending.reset();
  toolClick.invalidate();
  cancelDrag();
  clearHover();
}
void SituationMap::setAnimations(bool enabled) {
  animations = enabled;
  if (!enabled && alarmTimer.isActive()) {
    alarmTimer.stop();
    redrawSymbols();
  }
}
void SituationMap::changed(bool newAlert) {
  if (!manager)
    return;
  QSet<QString> active;
  for (auto &t : manager->all())
    if (distressed(t))
      active.insert(t.id);
  if (animations && showTargets && isVisible() &&
      (newAlert || !(active - alarms).isEmpty())) {
    pulse.restart();
    alarmTimer.start();
  } else if (active.isEmpty() || !showTargets)
    alarmTimer.stop();
  if (active != alarms)
    layoutCache.source = nullptr;
  alarms = std::move(active);
  redrawSymbols();
}
QColor SituationMap::color(const Target &t, bool own) {
  if (t.distress())
    return QColor("#ff6351");
  if (own)
    return QColor("#ffdb32");
  if (t.aircraft())
    return QColor("#edb4ff");
  if (t.fixed())
    return QColor("#45dfc0");
  if (t.resource())
    return QColor("#ffb159");
  return QColor("#eaf2f4");
}
double SituationMap::symbolAngle(const Target &t) const {
  if (t.fixed())
    return 0;
  auto ll = t.state.ll;
  if (std::abs(ll.y()) > 89.9999)
    return isWorld() ? t.state.heading
                     : normalizedHeading(t.state.heading - ll.x() - 45 +
                                         camera().rotation + polarRotation);
  auto forward = advanceKm(ll, t.state.heading, .01);
  if (isWorld())
    forward.rx() += 360 * std::round((ll.x() - forward.x()) / 360.);
  auto delta = screenPoint(forward) - screenPoint(ll);
  return normalizedHeading(
      qRadiansToDegrees(std::atan2(delta.x(), -delta.y())));
}
void SituationMap::icon(QPainter &p, const Target &t, bool own, double angle) {
  drawIcon(p, t, color(t, own), angle);
}
void SituationMap::drawIcon(QPainter &p, const Target &t, QColor ink,
                            double angle) {
  p.save();
  p.setRenderHint(QPainter::Antialiasing);
  p.setBrush(ink);
  const QColor edge("#0c191e");
  p.setPen(QPen(edge, 1.55, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  if (t.fixed()) {
    p.drawRect(QRectF(-6, -6, 12, 12));
    p.setBrush(edge);
    p.setPen(Qt::NoPen);
    if (t.kind == Kind::Base)
      p.drawRect(QRectF(-2, -2, 4, 4));
    else
      p.drawEllipse(QPointF(), 2., 2.);
  } else {
    p.rotate(angle);
    if (t.kind == Kind::Plane) {
      p.drawPolygon(QPolygonF{{0, -10},
                              {2, -3},
                              {9, 1},
                              {9, 3},
                              {1, 2},
                              {2, 7},
                              {-2, 7},
                              {-1, 2},
                              {-9, 3},
                              {-9, 1},
                              {-2, -3}});
    } else if (t.kind == Kind::Helicopter) {
      p.drawPolygon(QPolygonF{{-1, -4},
                              {1, -4},
                              {1, 6},
                              {4, 7},
                              {4, 9},
                              {-4, 9},
                              {-4, 7},
                              {-1, 6}});
      p.drawRoundedRect(QRectF(-3.8, -9, 7.6, 12), 3.6, 3.6);
      p.setPen(QPen(edge, 3.5, Qt::SolidLine, Qt::RoundCap));
      p.drawLine(-9, -1, 9, -5);
      p.setPen(QPen(ink, 1.6, Qt::SolidLine, Qt::RoundCap));
      p.drawLine(-9, -1, 9, -5);
    } else
      p.drawPolygon(QPolygonF{{0, -10}, {6, 7}, {0, 4}, {-6, 7}});
  }
  p.restore();
}
QList<Marker> SituationMap::markers() const {
  QList<Marker> out;
  if (!manager || !showTargets)
    return out;
  auto &cache = layoutCache;
  auto cam = camera();
  if (cache.source == manager && cache.revision == manager->revision() &&
      cache.frame == chartFrame() && cache.camera.rotation == cam.rotation &&
      cache.size == size() && cache.camera.center == cam.center &&
      cache.camera.zoom == cam.zoom && cache.world == isWorld() &&
      cache.names == namesVisible() && cache.selected == selected &&
      cache.ownShip == viewer.ownShip && cache.link == shipLink &&
      cache.scenario == scenario && cache.highlighted == highlighted)
    return cache.symbols;
  for (const auto &t : manager->all()) {
    if (!inDomain(t.state.ll))
      continue;
    auto anchor = screenPoint(t.state.ll);
    if (!containsChart(anchor))
      continue;
    int priority = distressed(t)            ? 0
                   : t.id == viewer.ownShip ? 1
                   : t.resource()           ? 2
                   : t.fixed()              ? 3
                                            : 4;
    out.append({t.id, anchor, anchor, {}, {}, priority});
  }
  std::stable_sort(out.begin(), out.end(),
                   [](auto &a, auto &b) { return a.priority < b.priority; });
  // Keep true anchors and use short leaders for coincident marks.
  Placement occupied;
  auto bounds = chartClip();
  const auto u = symbolScale();
  for (auto &m : out) {
    const double extent = (m.priority < 2    ? 12
                           : m.priority == 3 ? 6.5
                                             : 8.5) *
                          u;
    if (!occupied.available(around(m.anchor, extent)) ||
        !bounds.contains(around(m.anchor, extent))) {
      for (int j = 0; j < 24; ++j) {
        double a = (j % 8) * .7853981634;
        auto pos = m.anchor +
                   QPointF(std::cos(a), std::sin(a)) * (24 + 17 * (j / 8)) * u;
        if (bounds.contains(around(pos, extent)) &&
            occupied.available(around(pos, extent))) {
          m.pixel = pos;
          break;
        }
      }
    }
    occupied.insert(around(m.pixel, extent));
  }
  const double zoom = camera().zoom;
  QFontMetricsF metrics(uiFont(qRound(13 * u), true));
  auto label = [&](Marker &m) {
    if (!namesVisible())
      return;
    auto t = manager->find(m.id);
    bool key = m.priority < 2 || m.id == selected ||
               highlighted.contains(m.id) || scenario.contains(m.id);
    if (!key && zoom < (isWorld() ? 4. : 2.) && m.priority >= 2)
      return;
    QString caption = t->name;
    // Keep the association between the two vessels visible at pair-fit
    // scale. Exact speed is still available on hover and closer zooms.
    if (zoom >= (isWorld() ? 16. : 6.) && !t->fixed() &&
        (shipLink.isEmpty() || zoom > (isWorld() ? 24. : 8.)))
      caption += "  " + speedText(t->state.knots);
    caption = metrics.elidedText(caption, Qt::ElideRight, 175);
    double w = std::ceil(metrics.horizontalAdvance(caption)) + 16 * u;
    for (auto offset : QList<QPointF>{{27 * u, -11 * u},
                                      {-w - 27 * u, -11 * u},
                                      {-w / 2, -37},
                                      {-w / 2, 16},
                                      {15, 7},
                                      {-w - 15, 7},
                                      {15, -29},
                                      {-w - 15, -29}}) {
      QRectF box(m.pixel + offset, QSizeF(w, 22 * u));
      if (bounds.contains(box) && occupied.available(box)) {
        m.label = box;
        m.caption = caption;
        occupied.insert(box.adjusted(-3, -2, 3, 2));
        return;
      }
    }
    // Reserve distant callouts for priority targets in dense, small-scale
    // views.
    if (!key)
      return;
    for (double radius : {53., 78., 103.})
      for (double side : {-1., 1.})
        for (double shift : {-.5, 0., -1.}) {
          auto top = m.pixel.y() + side * radius - 10.;
          QRectF box(std::clamp(m.pixel.x() + w * shift, 3.,
                                std::max(3., width() - 3. - w)),
                     top, w, 22 * u);
          if (bounds.contains(box) && occupied.available(box)) {
            m.label = box;
            m.caption = caption;
            occupied.insert(box.adjusted(-3, -2, 3, 2));
            return;
          }
        }
  };
  for (auto &m : out)
    if (m.id == selected)
      label(m);
  for (auto &m : out)
    if (m.id != selected)
      label(m);
  cache = {manager,
           manager->revision(),
           size(),
           chartFrame(),
           cam,
           isWorld(),
           namesVisible(),
           selected,
           viewer.ownShip,
           shipLink,
           highlighted,
           scenario,
           out};
  return out;
}
QString SituationMap::hit(QPointF pos) const {
  if (!containsChart(pos))
    return {};
  QString found;
  double nearest = std::max(14., 12. * symbolScale());
  const auto placed = markers();
  for (const auto &m : placed) {
    if (!m.label.isEmpty() && m.label.contains(pos))
      return m.id;
    double k = norm(pos - m.pixel);
    if (k < nearest) {
      nearest = k;
      found = m.id;
    }
  }
  return found;
}
void SituationMap::drawPath(QPainter &p, const QList<QPointF> &input,
                            QColor ink, bool geodesic) const {
  if (input.size() < 2)
    return;
  QPainterPath path;
  auto prev = input.front();
  if (inDomain(prev))
    path.moveTo(screenPoint(prev));
  auto append = [&](QPointF q) {
    if (!isWorld() && (!inDomain(q) || !inDomain(prev))) {
      // A path selected on the world chart may pass outside the polar cap.
      // Break it at the current latitude limit instead of projecting southern
      // points through the pole.
      if (inDomain(q) != inDomain(prev)) {
        auto ratio = (polarLimit() - prev.y()) / (q.y() - prev.y());
        QPointF crossing(
            std::remainder(prev.x() +
                               ratio * std::remainder(q.x() - prev.x(), 360.),
                           360.),
            polarLimit());
        if (inDomain(q)) {
          path.moveTo(screenPoint(crossing));
          path.lineTo(screenPoint(q));
        } else
          path.lineTo(screenPoint(crossing));
      }
      prev = q;
      return;
    }
    if (isWorld() && std::abs(q.x() - prev.x()) > 180) {
      double seam = prev.x() > 0 ? 180 : -180;
      double span = q.x() + 2 * seam - prev.x();
      double y = std::abs(span) > 1.e-10
                     ? prev.y() + (q.y() - prev.y()) * (seam - prev.x()) / span
                     : q.y();
      path.lineTo(screenPoint({seam, y}));
      path.moveTo(screenPoint({-seam, y}));
    }
    path.lineTo(screenPoint(q));
    prev = q;
  };
  for (int i = 1; i < input.size(); ++i) {
    if (geodesic) {
      auto points = interpolateArc(prev, input[i], 20.);
      for (int j = 1; j < points.size(); ++j)
        append(points[j]);
    } else
      append(input[i]);
  }
  p.setBrush(Qt::NoBrush);
  p.setPen(QPen(ink.lightness() > 130 ? QColor(11, 20, 26, 220)
                                      : QColor(255, 255, 255, 225),
                4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.drawPath(path);
  p.setPen(QPen(ink, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.drawPath(path);
}
QColor SituationMap::routeColor(Zone z) {
  if (z == Zone::Pack)
    return QColor("#92b7ff");
  if (z == Zone::Marginal)
    return QColor("#6be3ce");
  return QColor("#edb4ff");
}
void SituationMap::drawGuides(QPainter &p, const QList<Marker> &placed) const {
  if (!showGuides || !guides || !inDomain(guides->origin))
    return;
  const auto &g = *guides;
  Placement occupied;
  for (auto &m : placed) {
    occupied.insert(around(m.pixel, 18));
    if (!m.label.isEmpty())
      occupied.insert(m.label);
  }
  occupied.insert(around(screenPoint(g.origin), 16));
  auto label = [&](const Nearest &n, QString name, QColor color) {
    if (!n.valid() || !inDomain(n.ll))
      return;
    auto pt = screenPoint(n.ll);
    if (!rect().contains(pt.toPoint()))
      return;
    p.setPen(QPen(Qt::white, 2));
    p.setBrush(color);
    p.drawEllipse(pt, 5, 5);
    auto text = name + "  " + QString::number(n.km, 'f', 1) + " km";
    p.setFont(uiFont(12, true));
    double w = p.fontMetrics().horizontalAdvance(text) + 16;
    auto bounds = chartClip();
    for (auto offset : QList<QPointF>{{10, -12},
                                      {-10 - w, -12},
                                      {-w / 2, -35},
                                      {-w / 2, 11},
                                      {12, -36},
                                      {-12 - w, 12}}) {
      QRectF box(pt + offset, QSizeF(w, 24));
      if (!bounds.contains(box) || !occupied.available(box))
        continue;
      occupied.insert(box);
      p.setPen(QPen(Qt::white, 1));
      p.drawRoundedRect(box, 5, 5);
      p.setPen(QColor("#10181c"));
      p.drawText(box, Qt::AlignCenter, text);
      break;
    }
  };
  p.save();
  bool same =
      g.ice.valid() && g.pack.valid() && distanceKm(g.ice.ll, g.pack.ll) < .01;
  label(g.ice, same ? "冰缘 / 密集冰界" : "冰缘", routeColor(Zone::Marginal));
  if (!same)
    label(g.pack, "密集冰界", routeColor(Zone::Pack));
  p.restore();
}
void SituationMap::drawTools(QPainter &p) const {
  if (showGuides && guides) {
    auto &g = *guides;
    if (g.pack.valid())
      drawPath(p, {g.origin, g.pack.ll}, routeColor(Zone::Pack), true);
    if (g.ice.valid())
      drawPath(p, {g.origin, g.ice.ll}, routeColor(Zone::Marginal), true);
  }
  auto path = points;
  if (editingTool && tool != Tool::Explore && !path.isEmpty() && !down) {
    auto q = coordinates(cursorPos);
    if (q && !(tool == Tool::Box && path.size() == 2))
      path << *q;
  }
  QColor ink("#ffdb32");
  if (tool == Tool::Box && path.size() >= 2) {
    auto a = path[0], b = path[1];
    double dx = std::remainder(b.x() - a.x(), 360.);
    QList<QPointF> ring;
    int n = std::max(1, int(std::ceil(std::abs(dx))));
    for (int i = 0; i <= n; ++i)
      ring.append({std::remainder(a.x() + dx * i / n, 360.), a.y()});
    for (int i = n; i >= 0; --i)
      ring.append({std::remainder(a.x() + dx * i / n, 360.), b.y()});
    ring << a;
    drawPath(p, ring, ink, false);
  } else if (tool == Tool::Route && !routeParts.isEmpty()) {
    for (const auto &part : routeParts)
      drawPath(p, part.path, routeColor(part.zone), false);
  } else
    drawPath(p, path, ink, true);
  for (auto q : points)
    if (inDomain(q)) {
      p.setPen(QPen(Qt::white, 1.5));
      p.setBrush(ink);
      p.drawEllipse(screenPoint(q), 4, 4);
    }
  if (probe && inDomain(*probe)) {
    auto pt = screenPoint(*probe);
    p.setBrush(QColor("#09598c"));
    p.setPen(QPen(Qt::white, 2));
    p.drawEllipse(pt, 5, 5);
    crosshair(p, pt);
  }
}
void SituationMap::drawAssociation(QPainter &p) const {
  auto a = manager->find(viewer.ownShip), b = manager->find(shipLink);
  if (!a || !b || !inDomain(a->state.ll) || !inDomain(b->state.ll))
    return;
  auto start = a->state.ll, end = b->state.ll;
  QPainterPath path;
  path.moveTo(screenPoint(start));
  if (isWorld() && std::abs(end.x() - start.x()) > 180.) {
    double edge = start.x() > 0 ? 180. : -180.;
    double span = end.x() + 2 * edge - start.x();
    double y = start.y() + (end.y() - start.y()) *
                               (span == 0 ? .5 : (edge - start.x()) / span);
    path.lineTo(screenPoint({edge, y}));
    path.moveTo(screenPoint({-edge, y}));
  }
  path.lineTo(screenPoint(end));
  const QColor ink(assisting ? "#55dbc0" : "#ffdb32");
  p.save();
  p.setBrush(Qt::NoBrush);
  QPen pen(ink, 2 * symbolScale());
  pen.setDashPattern({4., 3.});
  p.setPen(pen);
  p.drawPath(path);
  p.restore();
}
void SituationMap::paintSymbols(QPainter &p) {
  if (!manager)
    return;
  p.setRenderHint(QPainter::Antialiasing);
  p.setRenderHint(QPainter::TextAntialiasing);
  p.save();
  p.setClipPath(chartClip());
  if (showTargets)
    for (auto &id : trails)
      if (auto *t = manager->find(id)) {
        QList<QPointF> path;
        for (auto pt : t->track)
          path << pt.ll;
        path << t->state.ll;
        drawPath(p, path, QColor("#154fb1"), false);
        p.setPen(QPen(Qt::white, 1));
        p.setBrush(QColor("#154fb1"));
        QPointF last(-1e6, -1e6);
        for (auto pt : path)
          if (inDomain(pt)) {
            auto xy = screenPoint(pt);
            if (norm(xy - last) > 19) {
              p.drawEllipse(xy, 2.8, 2.8);
              last = xy;
            }
          }
      }
  if (!shipLink.isEmpty())
    drawAssociation(p);
  drawTools(p);
  auto placed = markers();
  for (const auto &m : std::as_const(placed))
    if (!m.label.isEmpty() &&
        std::abs(m.label.center().y() - m.pixel.y()) > 42.) {
      auto t = manager->find(m.id);
      auto ink = displayColor(*t);
      ink.setAlpha(175);
      p.setPen(QPen(ink, 1.2));
      p.drawLine(m.pixel, m.label.center());
    }
  for (const auto &m : std::as_const(placed)) {
    const auto &t = *manager->find(m.id);
    bool own = t.id == viewer.ownShip;
    auto ink = displayColor(t);
    if (m.anchor != m.pixel) {
      p.setPen(QPen(ink, 1.2));
      p.drawLine(m.anchor, m.pixel);
      p.setBrush(ink);
      p.drawEllipse(m.anchor, 2.2, 2.2);
    }
    p.save();
    p.translate(m.pixel);
    p.scale(symbolScale(), symbolScale());
    if (distressed(t) || own) {
      p.setBrush(QColor(21, 35, 41, 206));
      p.setPen(QPen(ink, 2.45));
      p.drawEllipse(QPointF(), 15., 15.);
      if (distressed(t) && alarmTimer.isActive()) {
        double phase = double(pulse.elapsed() % 1700) / 1700;
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(QColor(255, 99, 81, int(215 * (1 - phase))), 2));
        p.drawEllipse(QPointF(), 16 + phase * 13, 16 + phase * 13);
      }
    }
    if (t.id == selected || highlighted.contains(t.id)) {
      p.setBrush(QColor(38, 37, 24, 60));
      p.setPen(QPen(QColor(t.id == selected ? "#ffdb32" : "#d2a0ff"), 2));
      p.drawEllipse(QPointF(), 21., 21.);
    }
    drawIcon(p, t, ink, symbolAngle(t));
    if (scenario.contains(t.id)) {
      p.setPen(QPen(Qt::white, 1));
      p.setBrush(QColor("#7037a1"));
      p.drawEllipse(QPointF(9, -9), 4., 4.);
    }
    p.restore();
    if (!m.label.isEmpty()) {
      QColor fill = distressed(t) ? QColor("#e73f32")
                    : own         ? ink
                                  : QColor("#eff5f3");
      p.fillRect(m.label, fill);
      p.setFont(uiFont(qRound(13 * symbolScale()), true));
      p.setPen(distressed(t) ? QColor(Qt::white) : QColor("#151b1d"));
      p.drawText(m.label, Qt::AlignCenter, m.caption);
    }
  }
  drawGuides(p, placed);
  p.restore();
  if (!promptChanged && (!prompt.isEmpty() || !notice.isEmpty())) {
    p.setFont(uiFont(13, true));
    auto text = p.fontMetrics().elidedText(notice.isEmpty() ? prompt : notice,
                                           Qt::ElideRight, width() - 42);
    auto w = p.fontMetrics().horizontalAdvance(text) + 24;
    QRectF box((width() - w) * .5, 12, w, 32);
    p.setBrush(QColor(14, 52, 78, 234));
    p.setPen(Qt::NoPen);
    p.drawRoundedRect(box, 6, 6);
    p.setPen(Qt::white);
    p.drawText(box, Qt::AlignCenter, text);
  }
  drawHover(p);
}
void SituationMap::drawHover(QPainter &p) const {
  if (!hovering || down || tool != Tool::Explore)
    return;
  QString title;
  QStringList lines;
  if (auto t = manager->find(pointed)) {
    if (hit(cursorPos) != pointed)
      return;
    title = t->name;
    if (t->fixed())
      lines << t->typeName() << t->jurisdiction;
    else
      lines << speedText(t->state.knots) + "     " +
                   headingText(t->state.heading)
            << (exerciseAlerts.contains(t->id)
                    ? "演练 · " + exerciseAlerts.value(t->id)
                    : t->status());
    if (t->resource() && !t->aircraft())
      lines << t->rescue.task;
  } else if (hoverPosition && hasIceLayer()) {
    auto atlas = iceData();
    if (!atlas->regions)
      return;
    auto zone = atlas->regions->at(*hoverPosition).zone;
    if (zone == Zone::Outside)
      return;
    title = zoneName(zone);
    lines << "密集度  " + concentration(zone) << "USNIC   " + iceSummary();
  } else
    return;
  int w = 204, h = 42 + lines.size() * 21;
  const auto bounds = chartClip();
  QRectF box(0, 0, w, h);
  box.moveCenter(chartFrame().center());
  for (QPointF offset : {QPointF(18, 17), QPointF(-w - 18, 17),
                         QPointF(18, -h - 17), QPointF(-w - 18, -h - 17),
                         QPointF(-w * .5, 22), QPointF(-w * .5, -h - 22),
                         QPointF(22, -h * .5), QPointF(-w - 22, -h * .5)}) {
    QRectF candidate(cursorPos + offset, box.size());
    if (bounds.contains(candidate.adjusted(-4, -4, 4, 4))) {
      box = candidate;
      break;
    }
  }
  p.save();
  p.translate(box.topLeft());
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(15, 44, 66, 48));
  p.drawRoundedRect(1, 3, w, h, 8, 8);
  p.setBrush(QColor("#141a1d"));
  p.drawRoundedRect(0, 0, w, h, 8, 8);
  p.setFont(uiFont(15, true));
  p.setPen(Qt::white);
  p.drawText(14, 23, p.fontMetrics().elidedText(title, Qt::ElideRight, w - 28));
  p.setFont(uiFont(13));
  p.setPen(QColor("#b5c8cb"));
  int line = 45;
  for (auto &s : lines) {
    p.drawText(14, line, p.fontMetrics().elidedText(s, Qt::ElideRight, w - 28));
    line += 21;
  }
  p.restore();
}
void SituationMap::clearHover() {
  hoverDelay.stop();
  if (!hovering)
    return;
  hovering = false;
  pointed.clear();
  hoverPosition.reset();
  redrawSymbols();
}
void SituationMap::hover() {
  if (down || tool != Tool::Explore || !manager)
    return;
  pointed = hit(cursorPos);
  hoverPosition = coordinates(cursorPos);
  if (pointed.isEmpty()) {
    if (!hoverPosition || !hasIceLayer() || !iceData()->regions ||
        iceData()->regions->at(*hoverPosition).zone == Zone::Outside)
      return;
    if (auto land = landData();
        land && land->regions &&
        land->regions->at(*hoverPosition).zone == Zone::Land)
      return;
  }
  hovering = true;
  redrawSymbols();
}
void SituationMap::dispatch(Gesture g, QPointF pos) {
  if (!pick || !manager)
    return;
  if (!containsChart(pos))
    return;
  auto id = editingTool && (tool == Tool::Ice || tool == Tool::Coordinates)
                ? QString()
                : hit(pos);
  if (g == Gesture::DoubleClick && pending &&
      (pending->pixel - pos).manhattanLength() <=
          QApplication::startDragDistance())
    id = pending->id;
  auto ll = coordinates(pos);
  if (auto t = manager->find(id))
    ll = t->state.ll;
  clickDelay.stop();
  pending.reset();
  MapPick event{g, id, ll, pos};
  if (g == Gesture::Click && !editingTool) {
    pending = event;
    clickDelay.start(QApplication::doubleClickInterval());
    return;
  }
  // Finishing a two-point or single-point tool may switch back to Explore on
  // the first release. The second half of that gesture still belongs to it.
  if (g == Gesture::DoubleClick && toolClick.isValid() &&
      toolClick.elapsed() <= QApplication::doubleClickInterval() &&
      (toolPixel - pos).manhattanLength() <=
          QApplication::startDragDistance() &&
      !(editingTool && tool == Tool::Route)) {
    toolClick.invalidate();
    return;
  }
  bool toolPicked = g == Gesture::Click && editingTool;
  pick(event);
  if (toolPicked) {
    toolPixel = pos;
    toolClick.start();
  }
}
void SituationMap::mousePressEvent(QMouseEvent *e) {
  clearHover();
  cursorPos = pressed = e->position();
  if (!containsChart(pressed) && !onRing(pressed))
    return;
  if (e->button() == Qt::RightButton) {
    dispatch(Gesture::Menu, pressed);
    e->accept();
    return;
  }
  if (e->button() == Qt::LeftButton) {
    clickDelay.stop();
    pending.reset();
    down = true;
    moved = false;
    ignoreRelease = false;
  }
  BorelisMapWidget::mousePressEvent(e);
}
void SituationMap::mouseMoveEvent(QMouseEvent *e) {
  cursorPos = e->position();
  if (down && !moved) {
    if ((cursorPos - pressed).manhattanLength() <
        QApplication::startDragDistance())
      return;
    moved = true;
    if (freePan && !rotating())
      freePan();
  }
  BorelisMapWidget::mouseMoveEvent(e);
  if (down)
    return;
  auto id = hit(cursorPos);
  setCursor(onRing(cursorPos)           ? Qt::OpenHandCursor
            : !containsChart(cursorPos) ? Qt::ArrowCursor
            : id.isEmpty()              ? Qt::CrossCursor
                                        : Qt::PointingHandCursor);
  if (hovering && !id.isEmpty() && pointed == id) {
    redrawSymbols();
    return;
  }
  clearHover();
  if (!editingTool && containsChart(cursorPos))
    hoverDelay.start();
}
void SituationMap::mouseReleaseEvent(QMouseEvent *e) {
  BorelisMapWidget::mouseReleaseEvent(e);
  if (e->button() != Qt::LeftButton)
    return;
  bool click = down && !moved && !ignoreRelease && containsChart(pressed) &&
               containsChart(e->position()) &&
               (e->position() - pressed).manhattanLength() <
                   QApplication::startDragDistance();
  down = false;
  ignoreRelease = false;
  if (click)
    dispatch(Gesture::Click, e->position());
}
void SituationMap::mouseDoubleClickEvent(QMouseEvent *e) {
  if (e->button() != Qt::LeftButton)
    return;
  ignoreRelease = true;
  down = false;
  cancelDrag();
  clearHover();
  dispatch(Gesture::DoubleClick, e->position());
}
void SituationMap::wheelEvent(QWheelEvent *e) {
  if (!containsChart(e->position()))
    return;
  clearHover();
  clickDelay.stop();
  pending.reset();
  BorelisMapWidget::wheelEvent(e);
  if (!following.isEmpty() && manager)
    if (auto t = manager->find(following))
      focus(t->state.ll, camera().zoom);
}
void SituationMap::leaveEvent(QEvent *e) {
  clearHover();
  BorelisMapWidget::leaveEvent(e);
}
void SituationMap::keyPressEvent(QKeyEvent *e) {
  if (e->key() == Qt::Key_Escape && escape) {
    escape();
    return;
  }
  if ((e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) && finish) {
    finish();
    return;
  }
  BorelisMapWidget::keyPressEvent(e);
}
} // namespace borelis
