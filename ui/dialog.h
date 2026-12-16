#pragma once
#include <QDialog>
class QPushButton;
namespace borelis {
class ConsoleDialog final : public QDialog {
public:
  explicit ConsoleDialog(QWidget *parent);
  QPushButton *button(QString label, bool primary = true);
};
} // namespace borelis
