#include "dial.h"
#include "transition.h"
using namespace borelis;
namespace {
void expect(bool value, QString msg) {
  if (!value)
    throw QString("dial check failed: ") + msg;
}
} // namespace
void dialTests() {
  for (auto size : {QSize(1600, 900), QSize(1440, 900), QSize(1024, 768),
                    QSize(2560, 1080), QSize(1280, 720), QSize(620, 870)}) {
    DialState s;
    Dial initial(size, s);
    auto frame = initial.toPixels(initial.frame);
    expect(frame.center() == QPointF(size.width() / 2., size.height() / 2.),
           "center");
    if (size == QSize(1600, 900))
      expect(frame.width() == 750. && frame.height() == 750.,
             "reference frame");
    for (bool world : {false, true})
      for (int active = -1; active < int(categories.size()); ++active) {
        s = {};
        s.world = world;
        s.leftPane = world && active >= 0;
        s.rightPane = world && active < 0;
        s.active = active;
        if (active >= 0) {
          s.gaps[active] = 1.;
          s.open = 1.;
          s.leftScroll = s.leftRow = std::max(0, active - 3);
        }
        for (int row = 0; row <= int(tools.size() / 2) - 4; row++) {
          s.rightScroll = s.rightRow = row;
          Dial d(size, s);
          QString suffix = QString(" %1x%2 active=%3 row=%4 world=%5")
                               .arg(size.width())
                               .arg(size.height())
                               .arg(active)
                               .arg(row)
                               .arg(world);
          if (!world)
            expect(d.frame == initial.frame, "fixed circle" + suffix);
          for (const auto &b : d.buttons) {
            auto key = QString::number(int(b.key));
            if (b.opacity < .5)
              continue;
            expect(QRectF(0, 0, d.w, d.h).contains(b.path.boundingRect()),
                   "bounds " + key + suffix);
            auto hit = d.hit(b.box.center() * d.scale);
            if (b.enabled)
              expect(hit && hit->key == b.key, "button hit " + key + suffix);
            if (!d.drawer.isEmpty())
              expect(!d.drawer.intersects(b.path.boundingRect()),
                     "drawer overlap " + key + suffix);
            for (auto &other : d.buttons)
              if (other.opacity > .5 && &b != &other)
                expect(
                    !b.path.intersects(other.path) ||
                        (b.key == Command::Rate &&
                         other.key == Command::Play) ||
                        (b.key == Command::Play && other.key == Command::Rate),
                    "collision " + key + " / " +
                        QString::number(int(other.key)) + suffix);
          }
        }
      }
  }
  Transitions t(nullptr, [] {});
  t.setAnimations(false);
  t.expand(1);
  t.scroll(ZoneUI::Right, 99);
  t.setFocusView(true);
  expect(!t.busy() && t.state.open == 1 && t.state.focus == 1 &&
             t.state.gaps[1] == 1 && t.state.rightRow == 4,
         "instant transitions");
  t.projection(true);
  expect(!t.focused(), "projection focus");
  t.expand(-1);
  t.projection(false);
  expect(t.focused() && t.state.active == -1 && t.state.open == 0,
         "preserve focus / close");
}
