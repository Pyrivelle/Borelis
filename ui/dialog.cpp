#include "dialog.h"
#include "art.h"
#include <QPushButton>

namespace borelis {
namespace {
class DialogButton final : public QPushButton {
  bool primary;
  QPainterPath outline() const {
    return art::cut(QRectF(rect()).adjusted(1, 1, -1, -1), 8);
  }

public:
  DialogButton(QString text, bool primary, QWidget *parent)
      : QPushButton(text, parent), primary(primary) {
    setCursor(Qt::PointingHandCursor);
  }
  QSize sizeHint() const override {
    return {fontMetrics().horizontalAdvance(text()) + 44, 36};
  }
  bool hitButton(const QPoint &pos) const override {
    return outline().contains(pos);
  }
  void paintEvent(QPaintEvent *) override {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (!isEnabled())
      p.setOpacity(.48);
    auto paper = primary ? art::gold : QColor("#29353a");
    if (isDown())
      paper = paper.darker(125);
    else if (isEnabled() && underMouse())
      paper = primary ? art::white : QColor("#405056");
    art::fill(p, outline(), paper,
              hasFocus() ? art::white
              : primary  ? art::gold
                         : QColor("#74868b"),
              hasFocus() ? 2 : 1);
    art::text(p, text(), QRectF(rect()).center(), 14,
              primary ? art::ink : art::white, true, Qt::AlignHCenter,
              width() - 18);
  }
};
} // namespace
ConsoleDialog::ConsoleDialog(QWidget *parent) : QDialog(parent) {
  auto pal = palette();
  pal.setColor(QPalette::Window, "#141a1d");
  pal.setColor(QPalette::WindowText, art::white);
  pal.setColor(QPalette::Text, art::white);
  pal.setColor(QPalette::Base, "#1e272c");
  pal.setColor(QPalette::Button, "#29353a");
  pal.setColor(QPalette::ButtonText, art::white);
  pal.setColor(QPalette::Highlight, art::gold);
  pal.setColor(QPalette::HighlightedText, art::ink);
  pal.setColor(QPalette::PlaceholderText, art::grey);
  setPalette(pal);
  setStyleSheet(R"(
    QDialog {background:#141a1d; font:14px "Microsoft YaHei UI";}
    QLabel {color:#edf0ed;}
    QLineEdit, QPlainTextEdit, QAbstractSpinBox, QListWidget {
      background:#1e272c; color:#edf0ed; border:1px solid #536367;
      padding:6px; selection-background-color:#ffdb32;selection-color:#14191b;
    }
    QLineEdit:focus, QPlainTextEdit:focus, QAbstractSpinBox:focus, QListWidget:focus {
      border-color:#ffdb32;
    }
    QListWidget::item {padding:6px;}
    QPushButton {font:14px "Microsoft YaHei UI";}
  )");
}
QPushButton *ConsoleDialog::button(QString label, bool primary) {
  return new DialogButton(label, primary, this);
}
} // namespace borelis
