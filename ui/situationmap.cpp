#include "situationmap.h"
#include "geodesy.h"
#include <QApplication>
#include <QMouseEvent>
#include <QPainter>

namespace borelis {
namespace {
QFont uiFont(int size, bool bold = false) {
  QFont f("Microsoft YaHei UI");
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
  hoverDelay.setSingleShot(true);
  hoverDelay.setInterval(260);
  connect(&hoverDelay, &QTimer::timeout, this, [this] { hover(); });
  pulse.start();
  alarmTimer.setInterval(85);
  connect(&alarmTimer, &QTimer::timeout, this, [this] { redrawSymbols(); });
  noticeTimer.setSingleShot(true);
  connect(&noticeTimer, &QTimer::timeout, this, [this] {
    notice.clear();
    redrawSymbols();
  });
}
void SituationMap::notify(QString message) {
  notice = message;
  noticeTimer.start(2500);
  redrawSymbols();
}
void SituationMap::changed() {
  if (!manager)
    return;
  bool alarm = false;
  for (auto &t : manager->all())
    if (t.distress()) {
      alarm = true;
      break;
    }
  if (alarm && showTargets) {
    if (!alarmTimer.isActive())
      alarmTimer.start();
  } else
    alarmTimer.stop();
  redrawSymbols();
}
QColor SituationMap::color(const Target &t, bool own) {
  if (t.distress())
    return QColor("#d5283d");
  if (own)
    return QColor("#005cdd");
  if (t.aircraft())
    return QColor("#6941ac");
  if (t.fixed())
    return t.kind == Kind::Center ? QColor("#104965") : QColor("#08706b");
  if (t.resource())
    return QColor("#c3540a");
  return QColor("#235065");
}
double SituationMap::symbolAngle(const Target &t) const {
  if (t.fixed())
    return 0;
  auto ll = t.state.ll;
  if (!isWorld())
    return normalizedHeading(t.state.heading - ll.x() - 45);
  if (std::abs(ll.y()) > 89.9999)
    return t.state.heading;
  auto forward = advanceKm(ll, t.state.heading, .01);
  if (isWorld())
    forward.rx() += 360 * std::round((ll.x() - forward.x()) / 360.);
  auto delta = screenPoint(forward) - screenPoint(ll);
  return normalizedHeading(
      qRadiansToDegrees(std::atan2(delta.x(), -delta.y())));
}
void SituationMap::icon(QPainter &p, const Target &t, bool own, double angle) {
  p.save();
  auto ink = color(t, own);
  p.setRenderHint(QPainter::Antialiasing);
  p.setBrush(ink);
  p.setPen(QPen(Qt::white, 1.7, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  if (t.fixed()) {
    if (t.kind == Kind::Center) {
      p.drawEllipse(QPointF(), 10, 10);
      p.setPen(QPen(Qt::white, 1.6));
      p.setBrush(Qt::NoBrush);
      p.drawEllipse(QPointF(0, -2), 1.1, 1.1);
      p.drawLine(QPointF(-3, 5), QPointF(0, -1));
      p.drawLine(QPointF(3, 5), QPointF(0, -1));
      for (int side : {-1, 1})
        p.drawArc(QRectF(-5, -7, 10, 10), side > 0 ? -43 * 16 : 137 * 16,
                  86 * 16);
    } else {
      p.drawRoundedRect(QRectF(-9, -9, 18, 18), 3, 3);
      p.setPen(QPen(Qt::white, 1.8));
      p.setBrush(Qt::NoBrush);
      p.drawPolyline(QPolygonF{{-5, 5}, {-5, -1}, {0, -5}, {5, -1}, {5, 5}});
      p.drawLine(-2, 4, 2, 4);
      p.drawLine(-2, 1, 2, 1);
    }
  } else {
    p.rotate(angle);
    if (t.kind == Kind::Plane) {
      p.drawPolygon(QPolygonF{{0, -14},
                              {2, -10},
                              {2, -4},
                              {12, 3},
                              {12, 5},
                              {2, 2},
                              {1.5, 8},
                              {5, 10},
                              {5, 12},
                              {0, 11},
                              {-5, 12},
                              {-5, 10},
                              {-1.5, 8},
                              {-2, 2},
                              {-12, 5},
                              {-12, 3},
                              {-2, -4},
                              {-2, -10}});
    } else if (t.kind == Kind::Helicopter) {
      p.drawPolygon(QPolygonF{{-2, -5},
                              {2, -5},
                              {1, 8},
                              {5, 9},
                              {5, 11},
                              {-5, 11},
                              {-5, 9},
                              {-1, 8}});
      p.drawRoundedRect(QRectF(-4.5, -10, 9, 14), 4.5, 4.5);
      p.setPen(QPen(Qt::white, 3.6, Qt::SolidLine, Qt::RoundCap));
      p.drawLine(-10, -1, 10, -6);
      p.setPen(QPen(ink, 1.8, Qt::SolidLine, Qt::RoundCap));
      p.drawLine(-10, -1, 10, -6);
    } else {
      if (own || t.resource() || t.distress()) {
        p.drawPolygon(
            QPolygonF{{0, -14}, {7, -3}, {6, 10}, {-6, 10}, {-7, -3}});
        p.rotate(-angle);
        p.setPen(QPen(Qt::white, 2));
        if (t.distress()) {
          p.drawLine(0, -4, 0, 1);
          p.drawPoint(0, 4);
        } else if (t.resource()) {
          p.drawLine(-3, 0, 3, 0);
          p.drawLine(0, -3, 0, 3);
        } else {
          p.setBrush(Qt::white);
          p.drawEllipse(QPointF(), 2., 2.);
        }
      } else
        p.drawPolygon(QPolygonF{{0, -11}, {6, 8}, {0, 5}, {-6, 8}});
    }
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
      cache.size == size() && cache.camera.center == cam.center &&
      cache.camera.zoom == cam.zoom && cache.world == isWorld() &&
      cache.selected == selected && cache.ownShip == viewer.ownShip &&
      cache.scenario == scenario && cache.highlighted == highlighted)
    return cache.symbols;
  for (const auto &t : manager->all()) {
    if (!inDomain(t.state.ll))
      continue;
    auto anchor = screenPoint(t.state.ll);
    if (!QRectF(rect()).adjusted(-5, -5, 5, 5).contains(anchor))
      continue;
    int priority = t.distress()             ? 0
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
  auto bounds = QRectF(rect()).adjusted(2, 2, -2, -2);
  for (auto &m : out) {
    if (!occupied.available(around(m.anchor, 10)) ||
        !bounds.contains(around(m.anchor, 9))) {
      for (int j = 0; j < 24; ++j) {
        double a = (j % 8) * .7853981634;
        auto pos =
            m.anchor + QPointF(std::cos(a), std::sin(a)) * (24 + 17 * (j / 8));
        if (bounds.contains(around(pos, 12)) &&
            occupied.available(around(pos, 11))) {
          m.pixel = pos;
          break;
        }
      }
    }
    occupied.insert(around(m.pixel, 12));
  }
  const double zoom = camera().zoom;
  QFontMetricsF metrics(uiFont(12, true));
  auto label = [&](Marker &m) {
    auto t = manager->find(m.id);
    bool key = m.priority < 2 || m.id == selected ||
               highlighted.contains(m.id) || scenario.contains(m.id);
    if (!key && zoom < (isWorld() ? 4. : 1.7) && m.priority >= 2)
      return;
    QString caption = t->name;
    if (zoom >= (isWorld() ? 16. : 6.) && !t->fixed())
      caption += "  " + speedText(t->state.knots);
    caption = metrics.elidedText(caption, Qt::ElideRight, 175);
    double w = std::ceil(metrics.horizontalAdvance(caption)) + 12;
    for (auto offset : QList<QPointF>{{16, -11},
                                      {-w - 16, -11},
                                      {-w / 2, -37},
                                      {-w / 2, 16},
                                      {15, 7},
                                      {-w - 15, 7},
                                      {15, -29},
                                      {-w - 15, -29}}) {
      QRectF box(m.pixel + offset, QSizeF(w, 21));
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
                     top, w, 21);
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
  cache = {manager,  manager->revision(), size(),      cam,      isWorld(),
           selected, viewer.ownShip,      highlighted, scenario, out};
  return out;
}
QString SituationMap::hit(QPointF pos) const {
  QString found;
  double nearest = 14;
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
      // Break it at 60N instead of projecting southern points through the pole.
      if (inDomain(q) != inDomain(prev)) {
        auto ratio = (rim - prev.y()) / (q.y() - prev.y());
        QPointF crossing(
            std::remainder(prev.x() +
                               ratio * std::remainder(q.x() - prev.x(), 360.),
                           360.),
            rim);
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
  p.setPen(QPen(QColor(255, 255, 255, 225), 4, Qt::SolidLine, Qt::RoundCap,
                Qt::RoundJoin));
  p.drawPath(path);
  p.setPen(QPen(ink, 2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
  p.drawPath(path);
}
QColor SituationMap::routeColor(Zone z) {
  if (z == Zone::Pack)
    return QColor("#234fb9");
  if (z == Zone::Marginal)
    return QColor("#006960");
  return QColor("#843682");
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
    auto bounds = QRectF(rect()).adjusted(4, 4, -4, -4);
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
      p.setPen(Qt::white);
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
  QColor ink("#6c38a1");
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
  drawTools(p);
  p.restore();
  auto placed = markers();
  for (const auto &m : std::as_const(placed))
    if (!m.label.isEmpty() &&
        std::abs(m.label.center().y() - m.pixel.y()) > 42.) {
      auto t = manager->find(m.id);
      auto ink = color(*t, m.id == viewer.ownShip);
      ink.setAlpha(175);
      p.setPen(QPen(ink, 1.2));
      p.drawLine(m.pixel, m.label.center());
    }
  for (const auto &m : std::as_const(placed)) {
    const auto &t = *manager->find(m.id);
    bool own = t.id == viewer.ownShip;
    auto ink = color(t, own);
    if (m.anchor != m.pixel) {
      p.setPen(QPen(ink, 1.2));
      p.drawLine(m.anchor, m.pixel);
      p.setBrush(ink);
      p.drawEllipse(m.anchor, 2.2, 2.2);
    }
    p.save();
    p.translate(m.pixel);
    if (t.distress()) {
      double tphase = double(pulse.elapsed() % 1700) / 1700;
      p.setBrush(QColor(243, 47, 63, 33));
      p.setPen(QPen(QColor("#d5283d"), 1.5));
      p.drawEllipse(QPointF(), 15, 15);
      p.setBrush(Qt::NoBrush);
      p.setPen(QPen(QColor(220, 36, 58, int(215 * (1 - tphase))), 2));
      p.drawEllipse(QPointF(), 16 + tphase * 13, 16 + tphase * 13);
    } else if (own || highlighted.contains(t.id)) {
      p.setBrush(QColor(28, 111, 231, 32));
      p.setPen(QPen(own ? QColor("#076cdc") : QColor("#963aaf"), 1.5));
      p.drawEllipse(QPointF(), 14, 14);
    }
    icon(p, t, own, symbolAngle(t));
    if (t.id == selected)
      crosshair(p, QPointF());
    if (scenario.contains(t.id)) {
      p.setPen(QPen(Qt::white, 1));
      p.setBrush(QColor("#7037a1"));
      p.drawEllipse(QPointF(9, -9), 4., 4.);
    }
    p.restore();
    if (!m.label.isEmpty()) {
      bool strong = t.id == selected || own || t.distress();
      p.setBrush(strong ? ink : QColor(255, 255, 255, 236));
      p.setPen(Qt::NoPen);
      p.drawRoundedRect(m.label, 4, 4);
      p.setFont(uiFont(12, true));
      p.setPen(strong ? Qt::white : ink);
      p.drawText(m.label, Qt::AlignCenter, m.caption);
    }
  }
  drawGuides(p, placed);
  if (!prompt.isEmpty() || !notice.isEmpty()) {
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
            << t->status();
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
    lines << "密集度  " + concentration(zone)
          << "USNIC   " + atlas->iceDate.toString(Qt::ISODate);
  } else
    return;
  int w = 204, h = 42 + lines.size() * 21;
  auto x = cursorPos.x() + 18, y = cursorPos.y() + 17;
  if (x + w > width() - 6)
    x = std::max(5., cursorPos.x() - w - 18);
  if (y + h > height() - 6)
    y = std::max(5., cursorPos.y() - h - 15);
  p.save();
  p.translate(x, y);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(15, 44, 66, 48));
  p.drawRoundedRect(1, 3, w, h, 8, 8);
  p.setBrush(QColor("#142f46"));
  p.drawRoundedRect(0, 0, w, h, 8, 8);
  p.setFont(uiFont(15, true));
  p.setPen(Qt::white);
  p.drawText(14, 23, p.fontMetrics().elidedText(title, Qt::ElideRight, w - 28));
  p.setFont(uiFont(13));
  p.setPen(QColor("#d8edf9"));
  int line = 45;
  for (auto &s : lines) {
    p.drawText(14, line, p.fontMetrics().elidedText(s, Qt::ElideRight, w - 28));
    line += 21;
  }
  p.restore();
}
void SituationMap::clearHover() {
  hoverDelay.stop();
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
  auto id = hit(pos);
  // Opening the inspector can resize the viewport between the two clicks.
  if (g == Gesture::DoubleClick && !lastClicked.isEmpty())
    id = lastClicked;
  if (g == Gesture::Click)
    lastClicked = id;
  auto ll = coordinates(pos);
  if (auto t = manager->find(id))
    ll = t->state.ll;
  pick({g, id, ll, pos});
}
void SituationMap::mousePressEvent(QMouseEvent *e) {
  clearHover();
  cursorPos = pressed = e->position();
  if (e->button() == Qt::RightButton) {
    dispatch(Gesture::Menu, pressed);
    e->accept();
    return;
  }
  if (e->button() == Qt::LeftButton) {
    down = true;
    moved = false;
    ignoreRelease = false;
  }
  BorelisMapWidget::mousePressEvent(e);
}
void SituationMap::mouseMoveEvent(QMouseEvent *e) {
  cursorPos = e->position();
  if (down && !moved) {
    if (norm(cursorPos - pressed) < 4)
      return;
    moved = true;
    if (freePan)
      freePan();
  }
  BorelisMapWidget::mouseMoveEvent(e);
  if (down)
    return;
  auto id = hit(cursorPos);
  setCursor(id.isEmpty() ? Qt::CrossCursor : Qt::PointingHandCursor);
  if (hovering && !id.isEmpty() && pointed == id) {
    redrawSymbols();
    return;
  }
  clearHover();
  if (tool == Tool::Explore)
    hoverDelay.start();
}
void SituationMap::mouseReleaseEvent(QMouseEvent *e) {
  BorelisMapWidget::mouseReleaseEvent(e);
  if (e->button() != Qt::LeftButton)
    return;
  bool click =
      down && !moved && !ignoreRelease && norm(e->position() - pressed) < 4;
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
  clearHover();
  dispatch(Gesture::DoubleClick, e->position());
}
void SituationMap::wheelEvent(QWheelEvent *e) {
  clearHover();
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
