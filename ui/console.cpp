#include "console.h"
#include "shipdeck.h"
#include <cmath>

namespace borelis {
using namespace art;
using C = Command;
namespace {
void setup(QPainter &p, double scale) {
  p.setRenderHint(QPainter::Antialiasing);
  p.setRenderHint(QPainter::TextAntialiasing);
  p.scale(scale, scale);
}
class DrawerFrame final : public QWidget {
public:
  using QWidget::QWidget;
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.fillRect(rect(), QColor("#141a1d"));
    p.setPen(QColor("#aeb6af"));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    p.fillRect(0, 0, 3, height(), gold);
  }
};
} // namespace
// Transparent to input. The fixed artwork is rasterized only on a change of
// size or DPR; no readback or copy of the OpenGL chart is needed.
class Decoration final : public QWidget {
  Console &desk;
  QPixmap polar, plain, world;
  const QPixmap &cache(QPixmap &pix, bool lines) {
    const auto &d = desk.dial;
    auto dpr = devicePixelRatioF();
    if (pix.size() != size() * dpr || pix.devicePixelRatio() != dpr) {
      pix = QPixmap(size() * dpr);
      pix.setDevicePixelRatio(dpr);
      pix.fill(Qt::transparent);
      QPainter a(&pix);
      setup(a, d.scale);
      d.paintBackdrop(a, false);
      if (lines)
        d.paintBackdrop(a, true);
      // The usual aperture is fixed, so mask its background only once.
      a.setCompositionMode(QPainter::CompositionMode_Clear);
      a.setPen(Qt::NoPen);
      a.setBrush(Qt::black);
      if (d.state.world)
        a.drawRect(Dial(size(), DialState{true}).frame);
      else
        a.drawEllipse(QPointF(d.x, d.y), d.r, d.r);
    }
    return pix;
  }

public:
  Decoration(QWidget *host, Console &c) : QWidget(host), desk(c) {
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_NoSystemBackground);
    stackUnder(&desk);
  }
  void paintEvent(QPaintEvent *) override {
    auto &d = desk.dial;
    if (!d.w || d.state.focus >= 1)
      return;
    auto m = desk.map;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.save();
    if (d.state.world) {
      if (d.state.focus > 0) {
        QPainterPath outside;
        outside.addRect(QRectF(rect()));
        outside.addPath(m->chartClip());
        outside.setFillRule(Qt::OddEvenFill);
        p.setClipPath(outside);
      }
      p.drawPixmap(0, 0, cache(world, false));
    } else if (d.state.focus == 0) {
      p.drawPixmap(0, 0, cache(polar, true));
    } else {
      QPainterPath outside;
      outside.addRect(QRectF(rect()));
      outside.addPath(m->chartClip());
      outside.setFillRule(Qt::OddEvenFill);
      p.setClipPath(outside);
      p.drawPixmap(0, 0, cache(polar, true));
      p.setOpacity(d.state.focus * .85);
      p.drawPixmap(0, 0, cache(plain, false));
    }
    p.restore();
    setup(p, d.scale);
    auto cam = m->camera();
    d.paintBezel(p, cam.rotation, cam.center.manhattanLength() < .01,
                 desk.ringAngle);
    d.paintConnectors(p);
    if (d.state.world && m->gridVisible()) {
      for (int k = -165; k <= 165; k += 15) {
        auto pt = m->screenPoint({double(k), 0}) / d.scale;
        if (pt.x() < d.frame.left() || pt.x() > d.frame.right())
          continue;
        QString name = QString::number(std::abs(k)) + "°" +
                       (k > 0   ? "E"
                        : k < 0 ? "W"
                                : "");
        text(p, name, {pt.x(), d.frame.top() - 13}, 11, grey, false,
             Qt::AlignHCenter, 65, true);
      }
    }
    p.setOpacity(1 - d.state.focus);
    double bottom = d.h - 18;
    double inset = 20;
    auto info = desk.statusText.isEmpty() ? desk.coord : desk.statusText;
    text(p, info, {inset, bottom}, 13, grey, false, Qt::AlignLeft,
         d.x - inset - 120);
    if (!desk.iceText.isEmpty()) {
      bool history = m->historicalIce;
      bool stale =
          !m->iceData() || m->iceData()->iceDate < QDate::currentDate();
      QString message =
          m->iceData() ? "USNIC  " + m->iceSummary() : desk.iceText;
      if (!m->iceEnabled())
        message += " · 已隐藏";
      // Preserve the date warning even during the transition.
      if (history || stale)
        p.setOpacity(1.);
      text(p, message, {d.w - inset - (history ? 125 : 0), bottom}, 13,
           history ? gold
           : stale ? QColor("#d0c590")
                   : grey,
           false, Qt::AlignRight, d.x - inset - 120 - (history ? 125 : 0));
    }
  }
};
Console::Console(QWidget *host, Situation &s, QMenu *menu)
    : QWidget(host), scene(s), map(s.map),
      decoration(new Decoration(host, *this)), drawer(new DrawerFrame(host)),
      dataMenu(menu), toolMenu(new QMenu(host)),
      transitions(this, [this] { relayout(); }) {
  setObjectName("console");
  setMouseTracking(true);
  setAttribute(Qt::WA_NoSystemBackground);
  setFocusPolicy(Qt::NoFocus);
  dataMenu->setObjectName("mapData");
  toolMenu->setObjectName("moreTools");
  drawer->setObjectName("accordion");
  drawer->hide();
  targets = new TargetList(drawer, map);
  targets->choose = [this](const QString &id) {
    scene.selectFromList(id);
    map->setFocus();
  };
  scene.panel->setParent(drawer);
  scene.panel->opened = [this] { showInspector(); };
  scene.panel->openList = [this] { scene.openList(); };
  scene.toggleFocus = [this] { focusView(!focused()); };
  scene.switchProjection = [this](bool v) {
    setWorld(v);
    if (v && scene.page != Page::None) {
      if (focused())
        focusView(false);
      setPane(true, false);
    }
  };
  scene.closed = [this] { closeDrawer(); };
  scene.listRequested = [this](QString q) { showList(q); };
  scene.rowsChanged = [this](const QStringList &ids, bool reset) {
    targets->refresh(ids, reset);
    update();
  };
  scene.controlsChanged = [this] {
    if (deck)
      deck->update();
    if (auto b = dial.button(C::Play))
      update(dial.toPixels(b->box.adjusted(-77, -3, 75, 3)).toAlignedRect());
    if (scene.page == Page::List && scene.running())
      targets->list->viewport()->update();
    if (lastShowTargets != map->showTargets) {
      lastShowTargets = map->showTargets;
      update();
    }
  };
  scene.installMenus(dataMenu, toolMenu);
  animationAction = toolMenu->addAction("界面动效");
  animationAction->setCheckable(true);
  animationAction->setChecked(transitions.animations());
  connect(animationAction, &QAction::toggled, this, &Console::setAnimations);
  map->escape = [this] { escape(); };
  map->viewChanged = [this] {
    decoration->update();
    if (auto b = dial.button(C::Zero))
      update(dial.toPixels(b->box.adjusted(-2, -2, 2, 2)).toAlignedRect());
  };
  map->report = [this](QString value) {
    if (coord == value)
      return;
    coord = value;
    decoration->update(0, qRound(height() * .75), width() / 2,
                       height() / 4 + 1);
  };
  map->promptChanged = [this] { refreshPrompt(); };
  deck = new ShipDeck(host, *this, scene);
  scene.shipChanged = [this] { deck->sync(); };
  qApp->installEventFilter(this);
  setGeometry(host->rect());
  relayout();
}
Console::~Console() {
  qApp->removeEventFilter(this);
  map->promptChanged = {};
  map->viewChanged = {};
  map->report = {};
  map->escape = {};
  scene.closed = {};
  scene.controlsChanged = {};
  scene.listRequested = {};
  scene.rowsChanged = {};
  scene.toggleFocus = {};
  scene.switchProjection = {};
  scene.shipChanged = {};
  delete deck;
  delete decoration;
  delete drawer;
}
bool Console::busy() const {
  return transitions.busy() || (deck && deck->busy());
}
void Console::resizeEvent(QResizeEvent *) { relayout(); }
void Console::setStatus(QString text) {
  statusText = std::move(text);
  decoration->update();
}
void Console::setIceStatus(QString text, QString detail) {
  iceText = std::move(text);
  iceTip = std::move(detail);
  relayout();
}
void Console::setAnimations(bool value) {
  QSignalBlocker blocker(animationAction);
  animationAction->setChecked(value);
  transitions.setAnimations(value);
  map->setAnimations(value);
  if (!value && deck)
    deck->endAnimations();
}
void Console::refreshPrompt() {
  auto next = map->message();
  if (prompt != next) {
    prompt = next;
    relayout();
  } else
    update();
}
void Console::relayout() {
  auto unit = dial.scale;
  dial = Dial(size(), transitions.state);
  auto &d = dial;
  decoration->setGeometry(rect());
  double f = d.state.focus;
  double radius =
      !d.state.world && f > 0 ? d.r + f * (std::max(d.y, d.w / 5.2) - d.r) : 0.;
  map->setChartFrame(d.toPixels(d.frame), f > 0 ? 0 : 46 * d.scale,
                     radius * d.scale, f >= 1);
  if (unit != d.scale) {
    targets->setScale(d.scale);
    scene.panel->setScale(d.scale);
  }
  if (!prompt.isEmpty()) {
    auto fm = QFontMetricsF(art::font(15, true));
    auto w = std::clamp(fm.horizontalAdvance(prompt) + 70., 206.,
                        std::min(d.frame.width() * .72, 740.));
    auto box =
        centered(d.x, d.y + std::min(d.frame.height(), d.h) * .325, w, 44);
    d.buttons.append({C::Cancel, box, cut(box, 9)});
  }
  if (map->historicalIce && d.state.focus < 1) {
    auto box = centered(d.w - 77, d.h - 18, 114, 31);
    d.buttons.append(
        {C::Latest, box, cut(box, 8), ZoneUI::Single, 1 - d.state.focus});
  }
  QRegion mask;
  for (const auto &b : d.buttons) {
    auto bounds = d.toPixels(b.path.boundingRect().adjusted(-5, -5, 5, 5));
    mask += bounds.toAlignedRect();
  }
  setMask(mask);
  bool show = !d.drawer.isEmpty() && d.state.focus < 1;
  if (show) {
    auto area = d.toPixels(d.drawer).toAlignedRect();
    drawer->setGeometry(area);
    QRect content(3, 1, std::max(1, area.width() - 4),
                  qRound(349 * d.scale) - 2);
    targets->setGeometry(content);
    scene.panel->setGeometry(content);
    drawer->setAttribute(Qt::WA_TransparentForMouseEvents,
                         d.state.open < .95 || d.state.focus > .08);
  }
  drawer->setVisible(show);
  if (show && searchPending && d.state.open > .98 && d.state.focus < .02 &&
      scene.page == Page::List) {
    searchPending = false;
    targets->focusSearch();
  }
  if (deck)
    deck->arrange();
  decoration->update();
  update();
}
void Console::paintEvent(QPaintEvent *) {
  QPainter p(this);
  setup(p, dial.scale);
  for (auto &b : dial.buttons) {
    if (b.opacity <= .001)
      continue;
    p.save();
    p.setOpacity(b.opacity);
    if (b.key >= C::LeftUp && b.key <= C::RightDown) {
      auto pos = b.box.center();
      double sign = b.key == C::LeftUp || b.key == C::RightUp ? -1. : 1.;
      for (double side : {-1., 1.})
        line(p, pos + QPointF(57 * side, 0), pos + QPointF(19 * side, 0),
             b.enabled ? QColor(196, 205, 206, 133)
                       : QColor(175, 179, 181, 70));
      chevron(p, pos, sign == 1 ? 0 : 180,
              b.enabled ? (hot == b.key ? white : gold)
                        : QColor(147, 153, 148, 128),
              9);
      if (b.enabled)
        chevron(p, pos + QPointF(0, 6 * sign), sign == 1 ? 0 : 180,
                hot == b.key ? white : QColor(250, 220, 72, 170), 6);
    } else if (b.zone == ZoneUI::Left)
      drawCategory(p, b);
    else if (b.zone == ZoneUI::Right)
      drawTool(p, b);
    else
      drawSingle(p, b);
    p.restore();
  }
}
} // namespace borelis
