#pragma once
#include "dial.h"
#include "model.h"
#include <QWidget>

class QLineEdit;
class QListView;
class QLabel;
namespace borelis {
class SituationMap;
class TargetRows;
class TargetFilter;
class TargetList final : public QWidget {
public:
  TargetList(QWidget *, SituationMap *);
  void refresh(const QStringList &changed = {}, bool replace = false);
  void filter(Command category, QString query = {});
  void focusSearch();
  int count(Command) const;
  bool contains(Command, QString id) const;
  void setScale(double);
  std::function<void(QString)> choose;
  Command group() const { return category; }
  QLineEdit *search;
  QListView *list;

protected:
  void resizeEvent(QResizeEvent *) override;
  void wheelEvent(QWheelEvent *) override;
  bool eventFilter(QObject *, QEvent *) override;

private:
  void layoutRows();
  void emptyState();
  SituationMap *map;
  TargetRows *rows;
  TargetFilter *proxy;
  QLabel *empty;
  double scale = 1;
  Command category = Command::All;
  QPoint pressed;
  int scrollStart = 0;
  bool down = false, dragging = false;
};
} // namespace borelis
