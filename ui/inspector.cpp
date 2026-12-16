#include "inspector.h"
#include "art.h"
namespace borelis {
namespace {
// A resizable scroll area can shrink a wrapped field to one line when
// space is tight. Feed the actual wrap height back into the column.
class WrappedLabel final : public QLabel {
public:
  QSize minimumSizeHint() const override {
    auto hint = QLabel::minimumSizeHint();
    if (width() > 0)
      hint.setHeight(std::max(hint.height(), heightForWidth(width())));
    return hint;
  }

protected:
  void resizeEvent(QResizeEvent *event) override {
    QLabel::resizeEvent(event);
    if (event->size().width() != event->oldSize().width())
      updateGeometry();
  }
};
QLabel *label(QString text) {
  auto l = new WrappedLabel;
  l->setTextFormat(Qt::PlainText);
  l->setText(text);
  l->setWordWrap(true);
  l->setTextInteractionFlags(Qt::TextSelectableByMouse);
  return l;
}
class InspectorButton : public QPushButton {
public:
  using QPushButton::QPushButton;
  QSize sizeHint() const override {
    return {64, std::max(23, fontMetrics().height() + 10)};
  }
  QSize minimumSizeHint() const override { return {0, sizeHint().height()}; }
  bool hitButton(const QPoint &pt) const override {
    return objectName() == "back" || art::cut(QRectF(rect()), 6).contains(pt);
  }
  void paintEvent(QPaintEvent *) override {
    using namespace art;
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setRenderHint(QPainter::TextAntialiasing);
    double u = std::clamp(width() / 284., .67, 1.55);
    double y = height() * .5;
    if (objectName() == "back") {
      auto code = property("code").toString();
      double end = code.isEmpty() ? 10 : std::min(78., width() * .31);
      QColor accent = property("accent").value<QColor>();
      art::icon(p, Glyph::Back, {16 * u, y}, 19 * u,
                underMouse() ? gold : white);
      art::text(p, QPushButton::text(), {35 * u, y}, 19 * u,
                accent.isValid() ? accent : gold, true, Qt::AlignLeft,
                width() - end - 34 * u);
      art::text(p, code, {width() - 2., y}, 13 * u, grey, false, Qt::AlignRight,
                end - 4, true);
      line(p, {0., height() - 1.}, {double(width()), height() - 1.},
           QColor("#485254"));
      return;
    }
    auto path = art::cut(QRectF(rect()).adjusted(1, 1, -1, -1), 6);
    bool primary = objectName() == "primary";
    auto bg = primary ? (underMouse() ? white : gold)
                      : QColor(underMouse() ? "#415056" : "#242f34");
    if (!isEnabled())
      p.setOpacity(.45);
    if (isDown())
      bg = bg.darker(115);
    fill(p, path, bg, primary ? gold : QColor("#516268"));
    double fs = font().pixelSize() > 0 ? font().pixelSize() : 13;
    double extra = 0;
    if (property("locate").toBool()) {
      fs = 16 * u;
      art::icon(p, Glyph::Locate, {width() * .5 - 54 * u, y}, 18 * u, ink);
      extra = 10 * u;
    }
    art::text(p, QPushButton::text(), {width() * .5 + extra, y}, fs,
              primary ? ink : white, true, Qt::AlignHCenter,
              width() - 16 - 2 * extra);
  }
};
QPushButton *button(QString text, QObject *owner, std::function<void()> fn) {
  auto b = new InspectorButton(text);
  b->setToolTip(text);
  b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  b->setCursor(Qt::PointingHandCursor);
  b->setFocusPolicy(Qt::NoFocus);
  QObject::connect(b, &QPushButton::clicked, owner, std::move(fn));
  return b;
}
} // namespace
Inspector::Inspector(QWidget *parent) : QFrame(parent) {
  setObjectName("inspector");
  layout = new QVBoxLayout(this);
  layout->setSpacing(0);
  back = button("", this, [this] {
    if (openList)
      openList();
  });
  back->setObjectName("back");
  back->setAccessibleName("返回列表");
  layout->addWidget(back);
  scroll = new QScrollArea;
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setWidgetResizable(true);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  layout->addWidget(scroll, 1);
  locate = button("定位目标", this, [this] {
    if (locateAction)
      locateAction();
  });
  locate->setObjectName("primary");
  locate->setProperty("locate", true);
  layout->addSpacing(5);
  layout->addWidget(locate);
  locate->hide();
  setScale(1);
  hide();
}
void Inspector::setScale(double unit) {
  scale = std::clamp(unit, .7, 1.55);
  int side = qRound(11 * scale);
  layout->setContentsMargins(side, 0, side, side);
  back->setFixedHeight(qRound(51 * scale));
  locate->setFixedHeight(qRound(40 * scale));
  setStyleSheet(QString(R"(
    #inspector, #inspector QWidget {background:#141a1d;color:#edf0ed;font:%1px "Microsoft YaHei UI";}
    #inspector QLabel {background:transparent;}
    #inspector #sub, #inspector #key{color:#acb8ba;}
    #inspector #field{font-weight:600;color:#edf0ed;}
    #inspector #section{color:#ffdb32;border-bottom:1px solid #465357;font-weight:600;padding:3px 0 5px;}
    #inspector QSpinBox{background:#273337;border:1px solid #536367;padding:2px;}
    #inspector QListWidget{outline:none;border:0;}
    #inspector QListWidget::item{padding:5px 2px;border-bottom:1px solid #3b474b;}
    #inspector QListWidget::item:selected{color:#ffdb32;background:#3c3d30;}
    #inspector QListWidget::item:hover{background:#394245;}
    #inspector QScrollBar:vertical {background:#394548;width:4px;}
    #inspector QScrollBar::handle:vertical {background:#ffdb32;min-height:22px;}
    #inspector QScrollBar::add-line:vertical,#inspector QScrollBar::sub-line:vertical{height:0;}
    #inspector QScrollBar::add-page:vertical,#inspector QScrollBar::sub-page:vertical {background:none;}
  )")
                    .arg(qRound(14 * scale)));
  if (column)
    column->setSpacing(qRound(8 * scale));
  if (body)
    for (auto k : body->findChildren<QLabel *>("key"))
      k->setFixedWidth(qRound(78 * scale));
}
void Inspector::start(const QString &title, const QString &subtitle,
                      QColor accent) {
  fields.clear();
  if (auto old = scroll->takeWidget()) {
    old->hide();
    old->deleteLater();
  }
  body = new QWidget;
  column = new QVBoxLayout(body);
  column->setSizeConstraint(QLayout::SetMinimumSize);
  column->setContentsMargins(2, 7, 6, 9);
  column->setSpacing(qRound(8 * scale));
  column->setAlignment(Qt::AlignTop);
  back->setText(title);
  back->setProperty("code", QString());
  back->setProperty("accent", accent);
  back->setToolTip(title + "  ·  返回列表");
  showBack(true);
  locate->hide();
  locateAction = {};
  scroll->setWidget(body);
  if (!subtitle.isEmpty())
    note(subtitle);
  show();
  if (opened && !refreshing)
    opened();
}
void Inspector::pinLocation(QString id, std::function<void()> fn) {
  back->setProperty("code", id);
  back->update();
  locateAction = std::move(fn);
  locate->show();
}
int Inspector::scrollPosition() const {
  return scroll->verticalScrollBar()->value();
}
void Inspector::restoreScroll(int position) {
  if (position > 0)
    QTimer::singleShot(0, body, [this, position] {
      scroll->verticalScrollBar()->setValue(position);
    });
}
void Inspector::add(QWidget *child, int stretch) {
  column->addWidget(child, stretch);
}
void Inspector::section(QString text) {
  auto w = label(text);
  w->setObjectName("section");
  if (column->count())
    column->addSpacing(3);
  add(w);
}
void Inspector::row(QString title, QString data, QString key) {
  auto line = new QHBoxLayout;
  line->setSpacing(8);
  auto a = label(title);
  a->setObjectName("key");
  a->setFixedWidth(qRound(78 * scale));
  auto b = label(data.isEmpty() ? "未提供" : data);
  b->setObjectName("field");
  b->setToolTip(data);
  b->setAlignment(Qt::AlignRight | Qt::AlignTop);
  b->setMinimumWidth(0);
  QSizePolicy policy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  policy.setHeightForWidth(true);
  b->setSizePolicy(policy);
  line->addWidget(a, 0, Qt::AlignTop);
  line->addWidget(b, 1);
  column->addLayout(line);
  if (!key.isEmpty())
    fields[key] = b;
}
void Inspector::value(QString key, QString v) {
  if (auto w = fields.value(key)) {
    w->setText(v);
    w->setToolTip(v);
  }
}
void Inspector::tint(QString key, QColor color) {
  if (auto w = fields.value(key))
    w->setStyleSheet("font-weight:600;color:" + color.name() + ";");
}
QString Inspector::get(QString key) const {
  auto w = fields.value(key);
  return w ? w->text() : QString();
}
QLabel *Inspector::note(QString text) {
  auto l = label(text);
  l->setObjectName("sub");
  add(l);
  return l;
}
QPushButton *Inspector::action(QString text, std::function<void()> fn,
                               bool primary) {
  auto b = button(text, this, std::move(fn));
  if (primary)
    b->setObjectName("primary");
  add(b);
  return b;
}
void Inspector::actions(QString a, std::function<void()> fn, QString b,
                        std::function<void()> other) {
  auto line = new QHBoxLayout;
  line->setSpacing(8);
  line->addWidget(button(a, this, std::move(fn)), 1);
  line->addWidget(button(b, this, std::move(other)), 1);
  column->addLayout(line);
}
} // namespace borelis
