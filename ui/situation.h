#pragma once
#include "inspector.h"
#include "situationmap.h"
#include "store.h"

namespace borelis {
enum class Page {
  None,
  List,
  Detail,
  Point,
  Nearby,
  Track,
  Measure,
  Area,
  Route,
  Matches
};
class Situation : public QObject {
public:
  Situation(QWidget *host, SituationMap *, const QString &dbPath);
  ~Situation() override;
  void install(QBoxLayout *body, QBoxLayout *bar, QBoxLayout *foot,
               QMenu *data);
  void installMenus(QMenu *data, QMenu *tools);
  void setSpeed(int value);
  void setTargetsVisible(bool value);
  void clearSelection();
  void locateOwn();
  std::function<void()> controlsChanged, closed, toggleFocus;
  std::function<void()> shipChanged;
  bool sampleMode() const { return saved.has_value(); }
  void switchSample(std::optional<Dataset> data);
  std::function<void(const QString &)> listRequested;
  std::function<void(const QStringList &, bool)> rowsChanged;
  void layerChanged(MapData ice);
  void landChanged(MapData land);
  void projectionChanged();
  void select(QString id, bool locate = false);
  void selectFromList(QString id);
  void locate(QString id);
  void process(MapPick);
  void openList(QString query = {});
  void collapse();
  void setRunning(bool);
  void step(qint64 milliseconds);
  void commit(Packet packet);
  // Call on this object's thread. Returns affected target IDs after commit.
  QStringList acceptJson(const QByteArray &bytes);
  void compactToolbar(bool compact);
  void checkpoint();
  void inspectPoint(QPointF);
  void beginTool(Tool, QString origin = {});
  void cancelTool();
  void finishTool();
  void nearby(QString id, double radius = 500);
  // Resolve vessel or resource IDs, highlight unique visible objects, report
  // missing IDs.
  QStringList highlightIds(const QStringList &ids);
  void history(QString id);
  void follow(QString id);
  void toggleTrail(QString id);
  void toggleParticipant(QString id);
  void setOwn(QString id);
  void refreshDetails(bool environment = true);
  void contextMenu(MapPick);
  void saveStatus();
  void offerImport(const QString &);
  void jsonDialog();
  std::function<void(bool)> switchProjection;
  std::function<void()> selectDate;
  QWidget *host;
  SituationMap *map;
  Inspector *panel;
  Store db;
  TargetManager manager;
  Page page = Page::None;
  bool running() const { return motion.isActive(); }
  QPushButton *listButton = nullptr, *playButton = nullptr;
  QLabel *clockLabel = nullptr;
  int multiplier = 60;
  QString current;

private:
  struct SavedScene {
    Dataset data;
    Viewer viewer;
    QSet<QString> trails, participants;
  };
  std::optional<SavedScene> saved;
  void updateControls();
  void inspectTarget();
  void renderArea();
  void renderRoute();
  void renderMeasure();
  void environmentRows(QPointF);
  void updateEnvironment(QPointF);
  void toggleGuides();
  QPointer<QPushButton> guideButton;
  void targetActions(const Target &);
  void distress(QString id);
  void draft(QString id);
  void coordinateDialog();
  void showError(QString msg);
  void resetMode();
  bool requestImport(Packet);
  void tick();
  void toggleManaged(QString);
  void changePosition(QPointF, double);
  void importFile();
  void exportFile();
  void addTools(QMenu *);
  void frameTargets(const QSet<QString> &ids);
  void updatePrompt();
  void pointAdded(QPointF, QString id);
  QAction *symbols = nullptr;
  bool compact = false;
  QTimer motion;
  QElapsedTimer wallTime, environmentTime, dbTime;
  qint64 environmentSerial = 0;
  QString measuredFrom, measuredTo;
  bool editing = false;
  std::optional<QPointF> point;
  QHash<int, QAction *> rates;
  bool dirty = false;
};
} // namespace borelis
