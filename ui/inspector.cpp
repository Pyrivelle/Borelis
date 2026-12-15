#include "inspector.h"
namespace borelis {
namespace {
QLabel *label(QString text) {
  auto l = new QLabel;
  l->setTextFormat(Qt::PlainText);
  l->setText(text);
  l->setWordWrap(true);
  l->setTextInteractionFlags(Qt::TextSelectableByMouse);
  return l;
}
QPushButton *button(QString text, QObject *owner, std::function<void()> fn) {
  auto b = new QPushButton(text);
  b->setCursor(Qt::PointingHandCursor);
  b->setFocusPolicy(Qt::NoFocus);
  QObject::connect(b, &QPushButton::clicked, owner, std::move(fn));
  return b;
}
} // namespace
Inspector::Inspector(QWidget *parent) : QFrame(parent) {
  setObjectName("inspector");
  setFixedWidth(340);
  auto layout = new QVBoxLayout(this);
  layout->setContentsMargins(1, 0, 0, 0);
  layout->setSpacing(0);
  auto head = new QWidget;
  auto box = new QVBoxLayout(head);
  box->setContentsMargins(17, 12, 13, 14);
  box->setSpacing(7);
  auto top = new QHBoxLayout;
  back = button("‹  目标列表", this, [this] {
    if (openList)
      openList();
  });
  back->setObjectName("back");
  top->addWidget(back);
  top->addStretch();
  auto fold = button("收起  ›", this, [this] {
    if (closePanel)
      closePanel();
  });
  fold->setObjectName("fold");
  top->addWidget(fold);
  box->addLayout(top);
  name = label({});
  name->setObjectName("objectName");
  box->addWidget(name);
  subtitleLabel = label({});
  box->addWidget(subtitleLabel);
  layout->addWidget(head);
  scroll = new QScrollArea;
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setWidgetResizable(true);
  scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  layout->addWidget(scroll, 1);
  setStyleSheet(R"(
 QFrame#inspector {border-left:1px solid #cfdde6;background:white;}
 #inspector QLabel{font-size:13px;color:#153650;}
 #inspector QLabel#objectName{font-size:21px;font-weight:600;color:#102f47;}
 #inspector QLabel#sub{font-size:12px;color:#5d7386;}
 #inspector QLabel#key{color:#587184;}
 #inspector QLabel#field{font-weight:500;color:#17364a;}
 #inspector QLabel#section{background:#edf4f8;color:#22516f;font-size:13px;font-weight:600;padding:6px 9px;border-radius:4px;}
 #inspector QPushButton{padding:6px 9px;font-size:13px;}
 #inspector QPushButton#back,#inspector QPushButton#fold{background:white;color:#166393;border:0;padding:3px 2px;}
 #inspector QPushButton#back:hover,#inspector QPushButton#fold:hover{background:#e4f1fa;}
 #inspector QPushButton#primary{background:#176fa9;color:white;border-color:#176fa9;}
 #inspector QPushButton#primary:hover{background:#115b8e;}
 #inspector QLineEdit{border:1px solid #a4bed1;border-radius:5px;padding:8px;}
 #inspector QListWidget{outline:none;border:0;font-size:13px;}
 #inspector QListWidget::item{padding:8px 5px;border-bottom:1px solid #e7eef4;}
 #inspector QListWidget::item:selected{color:#124e77;background:#e1eff9;}
 #inspector QListWidget::item:hover{background:#f0f7fb;}
 #inspector QScrollBar:vertical {background:#f6f9fb;width:9px;}
 #inspector QScrollBar::handle:vertical {background:#b9cfdd;border-radius:4px;min-height:28px;}
 #inspector QScrollBar::add-line:vertical,#inspector QScrollBar::sub-line:vertical{height:0;}
 )");
  hide();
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
  column->setContentsMargins(16, 1, 14, 16);
  column->setSpacing(8);
  column->setAlignment(Qt::AlignTop);
  name->setToolTip(title);
  name->setText(
      name->fontMetrics().elidedText(title, Qt::ElideRight, width() - 34));
  subtitleLabel->setText(subtitle);
  showBack(true);
  subtitleLabel->setStyleSheet(
      "font-size:13px;color:" +
      (accent.isValid() ? accent.name() : QString("#466780")) + ";");
  scroll->setWidget(body);
  show();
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
  a->setFixedWidth(99);
  auto b = label(data.isEmpty() ? "未提供" : data);
  b->setObjectName("field");
  b->setAlignment(Qt::AlignRight | Qt::AlignTop);
  b->setMinimumWidth(0);
  b->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
  line->addWidget(a, 0, Qt::AlignTop);
  line->addWidget(b, 1);
  column->addLayout(line);
  if (!key.isEmpty())
    fields[key] = b;
}
void Inspector::value(QString key, QString v) {
  if (auto w = fields.value(key))
    w->setText(v);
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
