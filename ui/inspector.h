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
  void pinLocation(QString id, std::function<void()> fn);
  void setScale(double);
  // Incoming layer/target data can rebuild the contents while a different
  // pane is visible. Only user navigation should request a reveal.
  [[nodiscard]] QScopedValueRollback<bool> refreshInPlace() {
    return QScopedValueRollback<bool>(refreshing, true);
  }
  std::function<void()> opened;
  QLabel *note(QString text);
  QPushButton *action(QString text, std::function<void()> fn,
                      bool primary = false);
  void actions(QString a, std::function<void()> fn, QString b,
               std::function<void()> other);
  void add(QWidget *child, int stretch = 0);
  std::function<void()> closePanel, openList;

private:
  QWidget *body = nullptr;
  QPushButton *back, *locate;
  QVBoxLayout *layout;
  bool refreshing = false;
  std::function<void()> locateAction;
  double scale = 1;
  QScrollArea *scroll;
  QVBoxLayout *column = nullptr;
  QHash<QString, QLabel *> fields;
};
} // namespace borelis
