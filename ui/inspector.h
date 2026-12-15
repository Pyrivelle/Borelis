#pragma once
#include <QtWidgets>
namespace borelis {
class Inspector : public QFrame {
public:
  explicit Inspector(QWidget *parent);
  void start(const QString &title, const QString &subtitle, QColor accent = {});
  void section(QString text);
  void row(QString label, QString value, QString key = {});
  void value(QString key, QString value);
  void tint(QString key, QColor color);
  QString get(QString key) const;
  int scrollPosition() const;
  void restoreScroll(int);
  void showBack(bool visible) { back->setVisible(visible); }
  QLabel *note(QString text);
  QPushButton *action(QString text, std::function<void()> fn,
                      bool primary = false);
  void actions(QString a, std::function<void()> fn, QString b,
               std::function<void()> other);
  void add(QWidget *child, int stretch = 0);
  std::function<void()> closePanel, openList;

private:
  QWidget *body = nullptr;
  QLabel *name, *subtitleLabel;
  QPushButton *back;
  QScrollArea *scroll;
  QVBoxLayout *column = nullptr;
  QHash<QString, QLabel *> fields;
};
} // namespace borelis
