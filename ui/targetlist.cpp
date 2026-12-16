#include "targetlist.h"
#include "situationmap.h"
#include <QtWidgets>
namespace borelis {
using namespace art;
namespace {
bool matches(Command key, const Target &t, const SituationMap &map) {
  switch (key) {
  case Command::All:
    return true;
  case Command::Distress:
    return map.distressed(t);
  case Command::Resources:
    return t.resource();
  case Command::Stations:
    return t.fixed();
  case Command::Ships:
    return t.kind == Kind::Ship;
  case Command::Aircraft:
    return t.aircraft();
  case Command::Participants:
    return map.scenario.contains(t.id);
  default:
    return false;
  }
}
QString detail(const Target &t) {
  if (t.distress())
    return t.state.emergency;
  if (t.resource())
    return t.rescue.task;
  if (t.fixed())
    return t.typeName();
  return t.state.navigation;
}
} // namespace
class TargetRows final : public QAbstractListModel {
  QStringList ids;
  QHash<QString, int> positions;
  QHash<QString, quint8> membership;
  std::array<int, 7> totals{};
  void tally(const QString &id) {
    auto t = map->manager->find(id);
    auto before = membership.value(id);
    quint8 mask = 0;
    for (int i = 0; i < int(categories.size()); ++i) {
      int present = t && matches(categories[i].key, *t, *map);
      totals[i] += present - int((before >> i) & 1);
      mask |= present << i;
    }
    membership[id] = mask;
  }

public:
  SituationMap *map;
  TargetRows(QObject *parent, SituationMap *m)
      : QAbstractListModel(parent), map(m) {}
  int rowCount(const QModelIndex &parent = {}) const override {
    return parent.isValid() ? 0 : int(ids.size());
  }
  int count(Command key) const { return totals.at(indexOf(key)); }
  QVariant data(const QModelIndex &i, int role) const override {
    if (!i.isValid() || i.row() < 0 || i.row() >= ids.size())
      return {};
    auto id = ids[i.row()];
    if (role == Qt::UserRole)
      return id;
    if (const auto *t = map->manager->find(id)) {
      if (role == Qt::DisplayRole)
        return t->name;
      if (role == Qt::ToolTipRole || role == Qt::AccessibleTextRole)
        return t->name + "  " + id + "  " + t->typeName() + "  " +
               positionText(t->state.ll);
    }
    return {};
  }
  void update(const QStringList &affected, bool replace) {
    if (replace) {
      beginResetModel();
      ids = map->manager->all().keys();
      membership.clear();
      positions.clear();
      totals = {};
      for (int i = 0; i < ids.size(); ++i) {
        positions[ids[i]] = i;
        tally(ids[i]);
      }
      endResetModel();
      return;
    }
    for (const auto &id : affected) {
      if (!positions.contains(id)) {
        int row = ids.size();
        beginInsertRows({}, row, row);
        positions.insert(id, row);
        ids.append(id);
        tally(id);
        endInsertRows();
      } else {
        tally(id);
        auto row = index(positions.value(id));
        emit dataChanged(row, row);
      }
    }
  }
};
class TargetFilter final : public QSortFilterProxyModel {
  SituationMap *map;
  Command group = Command::All;
  QString search;

public:
  TargetFilter(QObject *p, SituationMap *m)
      : QSortFilterProxyModel(p), map(m) {}
  void set(Command key, QString value) {
    group = key;
    search = value.trimmed();
    invalidateFilter();
  }
  const Target *object(const QModelIndex &i) const {
    return map->manager->find(i.data(Qt::UserRole).toString());
  }
  bool filterAcceptsRow(int row, const QModelIndex &parent) const override {
    auto t = object(sourceModel()->index(row, 0, parent));
    if (!t || !matches(group, *t, *map))
      return false;
    if (search.isEmpty())
      return true;
    QString content = t->id + " " + t->name + " " + t->mmsi + " " +
                      t->rescue.resourceId + " " + t->typeName() + " " +
                      t->status() + " " + t->state.navigation + " " +
                      t->rescue.task + " " + map->exerciseAlerts.value(t->id);
    return content.contains(search, Qt::CaseInsensitive);
  }
  bool lessThan(const QModelIndex &a, const QModelIndex &b) const override {
    auto rank = [](const Target *t) {
      return !t ? 3 : t->kind == Kind::Ship ? 0 : t->fixed() ? 2 : 1;
    };
    auto left = rank(object(a)), right = rank(object(b));
    return left == right ? a.data(Qt::UserRole).toString() <
                               b.data(Qt::UserRole).toString()
                         : left < right;
  }
};
namespace {
class RowPaint final : public QStyledItemDelegate {
  SituationMap *map;
  const double &scale;

public:
  RowPaint(QObject *p, SituationMap *m, const double &unit)
      : QStyledItemDelegate(p), map(m), scale(unit) {}
  QSize sizeHint(const QStyleOptionViewItem &,
                 const QModelIndex &) const override {
    return {1, qRound(57 * scale)};
  }
  void paint(QPainter *p, const QStyleOptionViewItem &opt,
             const QModelIndex &index) const override {
    auto t = map->manager->find(index.data(Qt::UserRole).toString());
    if (!t)
      return;
    p->save();
    p->setRenderHint(QPainter::Antialiasing);
    p->translate(opt.rect.topLeft());
    p->scale(scale, scale);
    auto w = opt.rect.width() / scale;
    bool over = opt.state & QStyle::State_MouseOver;
    if (over || map->selected == t->id || (opt.state & QStyle::State_HasFocus))
      p->fillRect(QRectF(0, 0, w, 57), QColor(over ? "#394245" : "#3c3d30"));
    auto glyph = map->distressed(*t) ? Glyph::Alarm
                 : t->resource()     ? Glyph::Rescue
                 : t->fixed()        ? Glyph::Station
                 : t->aircraft()     ? Glyph::Plane
                                     : Glyph::Boat;
    auto color = map->distressed(*t)            ? red
                 : t->id == map->viewer.ownShip ? gold
                 : t->resource()                ? QColor("#76cfca")
                                                : QColor("#d7e0df");
    icon(*p, glyph, {25, 28}, 23, color);
    const auto code = t->resource() ? t->rescue.resourceId : t->id;
    text(*p, t->name, {48, 17}, 17, color, true, Qt::AlignLeft, w - 120);
    text(*p, code, {w - 16, 17}, 13, grey, false, Qt::AlignRight, 64, true);
    text(*p,
         map->exerciseAlerts.contains(t->id)
             ? "演练 · " + map->exerciseAlerts.value(t->id)
             : detail(*t),
         {48, 39}, 13, grey, false, Qt::AlignLeft, w - 77);
    line(*p, {10, 56}, {w - 8, 56}, QColor("#3b474b"));
    chevron(*p, {w - 10, 36}, 270, grey, 4);
    p->restore();
  }
};
} // namespace
TargetList::TargetList(QWidget *p, SituationMap *m) : QWidget(p), map(m) {
  setObjectName("targetList");
  rows = new TargetRows(this, m);
  proxy = new TargetFilter(this, m);
  proxy->setSourceModel(rows);
  proxy->sort(0);
  search = new QLineEdit(this);
  search->setObjectName("search");
  search->setAccessibleName("搜索目标");
  search->setPlaceholderText("名称、ID 或 MMSI");
  search->setClearButtonEnabled(true);
  list = new QListView(this);
  list->setObjectName("results");
  list->setModel(proxy);
  list->setItemDelegate(new RowPaint(list, m, scale));
  list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
  list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  list->setEditTriggers(QAbstractItemView::NoEditTriggers);
  list->setUniformItemSizes(true);
  list->setMouseTracking(true);
  list->setFrameShape(QFrame::NoFrame);
  list->viewport()->installEventFilter(this);
  empty = new QLabel(this);
  empty->setWordWrap(true);
  empty->setAlignment(Qt::AlignCenter);
  empty->setAttribute(Qt::WA_TransparentForMouseEvents);
  connect(search, &QLineEdit::textChanged, this, [this](QString text) {
    proxy->set(category, text);
    list->scrollToTop();
    emptyState();
  });
  connect(list, &QListView::activated, this, [this](const QModelIndex &idx) {
    if (idx.isValid() && choose)
      choose(idx.data(Qt::UserRole).toString());
  });
  connect(search, &QLineEdit::returnPressed, this, [this] {
    if (!choose || !proxy->rowCount())
      return;
    auto t = map->manager->find(search->text());
    if (t && matches(category, *t, *map))
      choose(t->id);
    else
      choose(proxy->index(0, 0).data(Qt::UserRole).toString());
  });
  refresh({}, true);
  setScale(1);
}
void TargetList::layoutRows() {
  auto margin = qRound(13 * scale);
  search->setGeometry(margin - 3, qRound(11 * scale) - 1,
                      width() - 2 * margin + 4, qRound(38 * scale));
  list->setGeometry(qRound(4 * scale) - 3, qRound(55 * scale) - 1,
                    width() - qRound(9 * scale) + 3,
                    std::max(1, height() - qRound(60 * scale)));
  empty->setGeometry(list->geometry().adjusted(8, 0, -8, 0));
  list->verticalScrollBar()->setSingleStep(qRound(19 * scale));
}
void TargetList::resizeEvent(QResizeEvent *) { layoutRows(); }
void TargetList::setScale(double unit) {
  scale = std::max(.67, unit);
  setStyleSheet(QString(R"(
   #targetList, #results { background:#141a1d; border:0; outline:none; }
   #search {font: %1px "Microsoft YaHei UI"; color:#ecf0ee; background:#1b2125;
     border:1px solid #667075; padding:0 8px; selection-background-color:#526169;}
   #search:focus {border-color:#fcda39;}
   #targetList QLabel {color:#acb8ba;font-size:%1px;background:transparent;}
   #results QScrollBar:vertical {width:4px; background:#465254;}
   #results QScrollBar::handle:vertical {background:#ffdb32; min-height:16px;}
   #results QScrollBar::sub-line:vertical, #results QScrollBar::add-line:vertical {height:0px;}
   #results QScrollBar::add-page:vertical, #results QScrollBar::sub-page:vertical {background:none;}
  )")
                    .arg(qRound(15 * scale)));
  QPalette palette = search->palette();
  palette.setColor(QPalette::PlaceholderText, "#b7c2c4");
  search->setPalette(palette);
  layoutRows();
  list->doItemsLayout();
}
void TargetList::emptyState() {
  empty->setText(category == Command::Participants && search->text().isEmpty()
                     ? "尚未添加推演目标，当前所有动态目标参与模拟。"
                     : "没有匹配的目标");
  empty->setVisible(proxy->rowCount() == 0);
}
void TargetList::refresh(const QStringList &changed, bool replace) {
  auto bar = list->verticalScrollBar();
  int y = bar->value();
  auto first = list->indexAt({1, 1});
  QPersistentModelIndex anchor(first);
  int top = list->visualRect(first).top();
  rows->update(changed, replace);
  if (!replace && anchor.isValid() && y > 0) {
    list->doItemsLayout();
    bar->setValue(bar->value() + list->visualRect(anchor).top() - top);
  }
  emptyState();
}
int TargetList::count(Command key) const { return rows->count(key); }
bool TargetList::contains(Command key, QString id) const {
  auto *t = map->manager->find(id);
  return t && matches(key, *t, *map);
}
void TargetList::filter(Command key, QString query) {
  bool retain = category == key && query.isNull();
  category = key;
  if (!retain) {
    if (search->text() == query)
      proxy->set(category, query);
    else
      search->setText(query);
    list->scrollToTop();
    list->setCurrentIndex({});
  }
  emptyState();
  list->viewport()->update();
}
void TargetList::focusSearch() {
  search->setFocus(Qt::ShortcutFocusReason);
  search->selectAll();
}
void TargetList::wheelEvent(QWheelEvent *e) {
  auto bar = list->verticalScrollBar();
  auto dy = e->pixelDelta().isNull()
                ? qRound(e->angleDelta().y() * 57 * scale / 120)
                : e->pixelDelta().y();
  bar->setValue(bar->value() - dy);
  e->accept();
}
bool TargetList::eventFilter(QObject *watched, QEvent *event) {
  if (watched != list->viewport())
    return false;
  if (event->type() == QEvent::Wheel) {
    wheelEvent(static_cast<QWheelEvent *>(event));
    return true;
  }
  if (event->type() == QEvent::UngrabMouse) {
    down = dragging = false;
    return false;
  }
  if (event->type() != QEvent::MouseButtonPress &&
      event->type() != QEvent::MouseMove &&
      event->type() != QEvent::MouseButtonRelease &&
      event->type() != QEvent::MouseButtonDblClick)
    return false;
  auto e = static_cast<QMouseEvent *>(event);
  auto pos = e->position().toPoint();
  if ((event->type() == QEvent::MouseButtonPress ||
       event->type() == QEvent::MouseButtonDblClick) &&
      e->button() == Qt::LeftButton) {
    search->clearFocus();
    pressed = pos;
    down = true;
    dragging = false;
    scrollStart = list->verticalScrollBar()->value();
    return true;
  }
  if (!down)
    return false;
  dragging |=
      (pos - pressed).manhattanLength() >= QApplication::startDragDistance();
  if (event->type() == QEvent::MouseMove && dragging)
    list->verticalScrollBar()->setValue(scrollStart + pressed.y() - pos.y());
  if (event->type() == QEvent::MouseButtonRelease) {
    down = false;
    auto index = list->indexAt(pos);
    if (!dragging && index.isValid() && index == list->indexAt(pressed) &&
        choose)
      choose(index.data(Qt::UserRole).toString());
  }
  return true;
}
} // namespace borelis
