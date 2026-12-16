#include "console.h"
#include "dialog.h"
#include "ice.h"
#include "shipdeck.h"
#include "version.h"
#include <QtConcurrent>
#include <QtWidgets>
#include <gdal_priv.h>
using namespace borelis;
#ifdef BORELIS_TESTS
void exercise(Situation &, const QString &, QTextStream &);
void dialTests();
void exerciseConsole(Console &, Situation &, const QString &, QTextStream &);
void exerciseShip(Console &, Situation &, const QString &, QTextStream &);
#endif

class Window : public QWidget {
public:
  SituationMap *map = new SituationMap(this);
  Situation *scene;
  MapData historic;
  bool offlineMode = false;
  bool loadingHistory = false;
  int historyRequest = 0;
  QString currentStatus, currentDetail;
  Console *console = nullptr;
  QString iceStatus, iceTip;
  void resizeEvent(QResizeEvent *event) override {
    QWidget::resizeEvent(event);
    if (console)
      console->setGeometry(rect());
  }
  ~Window() override {
    delete console;
    delete scene;
  }
  void closeEvent(QCloseEvent *event) override {
    try {
      scene->checkpoint();
    } catch (const QString &e) {
      QMessageBox::warning(this, "无法保存态势", e);
      event->ignore();
      return;
    }
    QWidget::closeEvent(event);
  }
  void showLive() {
    ++historyRequest;
    if (loadingHistory) {
      loadingHistory = false;
      console->setStatus({});
    }
    historic.reset();
    map->historicalIce = false;
    map->setIce(ice);
    scene->layerChanged(ice);
    iceMessage(currentStatus, currentDetail);
  }
  void loadHistory(QDate day) {
    int request = ++historyRequest;
    loadingHistory = true;
    console->setStatus("正在读取历史冰图…");
    auto worker = new QFutureWatcher<IceResult>(this);
    connect(worker, &QFutureWatcher<IceResult>::finished, this,
            [this, worker, day, request] {
              if (request != historyRequest) {
                worker->deleteLater();
                return;
              }
              loadingHistory = false;
              auto r = worker->result();
              worker->deleteLater();
              console->setStatus({});
              if (!r.atlas) {
                if (QCoreApplication::arguments().contains("--capture")) {
                  iceDetail = r.status + " " + r.detail;
                  return;
                }
                QMessageBox::warning(this, "未能载入指定日期",
                                     day.toString(Qt::ISODate) + "  " +
                                         r.status + "\n" + r.detail +
                                         "\n保留当前冰图。");
                return;
              }
              historic = r.atlas;
              map->setIce(historic);
              map->historicalIce = true;
              scene->layerChanged(historic);
              map->showIce(true);
              iceStatus = "历史  " + day.toString(Qt::ISODate) + "  USNIC";
              iceTip = historic->info + "\n" + r.status + " " + r.detail;
              console->setIceStatus(iceStatus, iceTip);
            });
    worker->setFuture(
        QtConcurrent::run(iceForDate, iceFolder(), day, !offlineMode));
  }
  void chooseHistory() {
    ConsoleDialog d(this);
    d.setWindowTitle("历史冰情");
    auto col = new QVBoxLayout(&d);
    col->addWidget(new QLabel("USNIC 每日北极冰图，优先读取本地缓存。"));
    auto date = new QDateEdit(historic ? historic->iceDate
                              : ice    ? ice->iceDate.addDays(-1)
                                       : QDate::currentDate().addDays(-1));
    date->setMaximumDate(QDate::currentDate());
    date->setCalendarPopup(true);
    date->setDisplayFormat("yyyy-MM-dd");
    col->addWidget(date);
    auto list = new QListWidget;
    col->addWidget(list);
    for (auto f : QDir(iceFolder())
                      .entryList({"????-??-??.zip"}, QDir::Files,
                                 QDir::Name | QDir::Reversed)) {
      auto day = QDate::fromString(f.left(10), Qt::ISODate);
      if (day.isValid())
        list->addItem(f.left(10) + "    本地缓存");
    }
    connect(list, &QListWidget::itemClicked, &d, [date](QListWidgetItem *i) {
      date->setDate(QDate::fromString(i->text().left(10), Qt::ISODate));
    });
    auto go = d.button(offlineMode ? "读取本地冰图" : "载入所选日期");
    col->addWidget(go);
    connect(go, &QPushButton::clicked, &d, &QDialog::accept);
    if (d.exec() == QDialog::Accepted)
      loadHistory(date->date());
  }
  int generation = 0;
  QAction *refresh;
  MapData ice;
  bool checking = false;
  QString iceDetail;
  void iceMessage(QString msg, QString detail = {}) {
    currentStatus = msg;
    currentDetail = detail;
    if (historic)
      return;
    auto prefix = ice ? ice->iceDate.toString(Qt::ISODate) + " · " : "";
    iceStatus = "USNIC  " + prefix + msg;
    iceDetail = detail;
    iceTip = (ice ? ice->info + "\n" : "") + detail + "\n" + iceFolder();
    console->setIceStatus(iceStatus, iceTip);
  }
  void applyIce(MapData a) {
    ice = a;
    if (historic)
      return;
    map->setIce(a);
    scene->layerChanged(a);
  }
  void updateIce(bool offline = false) {
    if (checking)
      return;
    checking = true;
    refresh->setEnabled(false);
    iceMessage("检查本地冰图…");
    auto cache = new QFutureWatcher<MapData>(this);
    auto folder = iceFolder();
    connect(cache, &QFutureWatcher<MapData>::finished, this, [=] {
      auto a = cache->result();
      cache->deleteLater();
      if (a && (!ice || a->iceDate > ice->iceDate))
        applyIce(a);
      auto current = ice ? ice->iceDate : QDate();
      if (offline || current == QDate::currentDate()) {
        iceMessage(offline ? (ice ? "离线缓存" : "无离线冰图") : "今日缓存");
        checking = false;
        refresh->setEnabled(true);
        return;
      }
      iceMessage("检查更新…");
      auto fetch = new QFutureWatcher<IceResult>(this);
      connect(fetch, &QFutureWatcher<IceResult>::finished, this, [=] {
        auto result = fetch->result();
        fetch->deleteLater();
        if (result.atlas)
          applyIce(result.atlas);
        iceMessage(result.status, result.detail);
        checking = false;
        refresh->setEnabled(true);
      });
      fetch->setFuture(QtConcurrent::run(fetchIce, folder, current));
    });
    auto existing = ice;
    cache->setFuture(QtConcurrent::run(
        [=] { return existing ? existing : cachedIce(folder); }));
  }
  explicit Window(QString dbPath) {
    offlineMode = QCoreApplication::arguments().contains("--offline");
    scene = new Situation(this, map, dbPath);
    scene->selectDate = [this] { chooseHistory(); };
    setWindowTitle(QString("Borelis v%1  ·  北极搜救态势与船端演练")
                       .arg(QCoreApplication::applicationVersion()));
    QSize initial(1600, 900);
    bool shots = QCoreApplication::arguments().contains("--capture");
    if (!shots)
      initial = initial.boundedTo(
          QGuiApplication::primaryScreen()->availableGeometry().size() * .94);
    resize(initial);
    setMinimumSize(620, 440);
    if (shots)
      setFixedSize(initial);
    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(map);
    auto menu = new QMenu(this);
    console = new Console(this, *scene, menu);
    if (shots)
      console->setAnimations(false);
    console->showLatest = [this] { showLive(); };
    menu->addAction("历史冰情…", this, [this] { chooseHistory(); });
    refresh = menu->addAction("检查冰区更新", this, [this] {
      showLive();
      updateIce(offlineMode);
    });
    menu->addAction("打开冰区缓存目录", this, [] {
      QDir().mkpath(iceFolder());
      QDesktopServices::openUrl(QUrl::fromLocalFile(iceFolder()));
    });
    menu->addSeparator();
    menu->addAction("选择底图目录", this, [this] {
      open(QFileDialog::getExistingDirectory(this, "选择数据目录"));
    });
    menu->addAction("打开陆地面或海岸线 (.shp)", this, [this] {
      open(QFileDialog::getOpenFileName(this, "打开陆地面或海岸线", {},
                                        "Shapefile (*.shp)"));
    });
    menu->addAction("指定源坐标系并打开 (.shp)", this, [this] {
      auto path = QFileDialog::getOpenFileName(this, "选择图层", {},
                                               "Shapefile (*.shp)");
      if (!path.isEmpty())
        specify(path);
    });
    setStyleSheet(R"(
      QToolTip {background:#0b1115;color:#edf0ed;border:1px solid #859194;padding:5px;}
      QMenu {background:#141a1d;color:#edf0ed;border:1px solid #728285;padding:5px;font:14px "Microsoft YaHei UI";}
      QMenu::item {padding:8px 24px;}
      QMenu::item:selected {background:#ffdb32;color:#14191b;}
      QMenu::item:disabled {color:#819096;}
      QMenu::separator {height:1px;background:#344348;margin:4px 8px;}
      QDialog {font:14px "Microsoft YaHei UI";}
    )");
  }
  void specify(QString path) {
    auto code = QInputDialog::getText(this, "指定源坐标系",
                                      "输入源 CRS，例如 EPSG:4326");
    if (!code.isEmpty())
      open(path, code);
  }
  void open(QString path, QString crs = {}) {
    if (path.isEmpty())
      return;
    auto id = ++generation;
    console->setStatus("正在读取地图…");
    auto w = new QFutureWatcher<MapData>(this);
    connect(w, &QFutureWatcher<MapData>::finished, this, [=] {
      auto a = w->result();
      w->deleteLater();
      if (id != generation)
        return;
      console->setStatus({});
      if (!a->error.isEmpty()) {
        if (a->error.contains("缺少有效 .prj")) {
          QMessageBox::warning(this, "需要源坐标系", a->error);
          specify(a->path);
        } else
          QMessageBox::warning(this, "无法加载地图",
                               a->error + "\n请通过「地图数据」重新选择。");
        return;
      }
      QSettings settings;
      settings.setValue("path", a->path);
      settings.setValue("crs", crs);
      console->setStatus(a->warning);
      map->setAccessibleDescription(a->info);
      map->setData(a);
      scene->landChanged(a);
    });
    w->setFuture(QtConcurrent::run([=] { return loadMap(path, crs); }));
  }
};
QString findSource() {
  auto dir = QCoreApplication::applicationDirPath();
  for (auto path : {dir + "/10m_physical", dir + "/../10m_physical",
                    QDir::currentPath() + "/10m_physical"})
    if (QDir(path).exists())
      return QDir(path).canonicalPath();
  return QDir::currentPath();
}
void capture(Window &w, QString folder, QTextStream &out) {
  QDir().mkpath(folder);
  auto m = w.map;
  auto snap = [&](QString name) {
    QApplication::processEvents();
    QPointF pos(m->width() / 2., m->height() / 2.);
    QMouseEvent hover(QEvent::MouseMove, pos, m->mapToGlobal(pos), Qt::NoButton,
                      Qt::NoButton, Qt::NoModifier);
    QApplication::sendEvent(m, &hover);
    QApplication::processEvents();
    if (!w.grab().save(folder + "/" + name + ".png"))
      throw QString("capture failed");
  };
  auto draw = [&] {
    auto start = m->frames;
    QElapsedTimer timeout;
    timeout.start();
    m->update();
    while (m->frames == start) {
      QApplication::processEvents(QEventLoop::AllEvents, 5);
      if (timeout.elapsed() > 3000)
        throw QString("render timeout");
    }
    m->synchronize();
  };
  QElapsedTimer timer;
  timer.start();
  auto a = loadMap(findSource());
  if (!a->error.isEmpty())
    throw a->error;
  out << m->renderer << "\n" << a->info << "\nCPU ms " << timer.elapsed();
  m->setData(a);
  w.scene->landChanged(a);
  draw();
  out << " through GL ms " << timer.elapsed() << " DPR "
      << m->devicePixelRatioF() << "\n";
#ifdef BORELIS_TESTS
  if (QCoreApplication::arguments().contains("--ship-check")) {
    exerciseShip(*w.console, *w.scene, folder, out);
    return;
  }
#endif
  if (QCoreApplication::arguments().contains("--matrix") &&
      !QCoreApplication::arguments().contains("--exercise"))
    return;
  snap("polar");
  w.console->setWorld(true);
  snap("world");
  w.console->setWorld(false);
  m->focus({-169, 66.5}, 10);
  snap("bering");
  m->focus({16, 78}, 6);
  auto p = m->camera();
  w.console->setWorld(true);
  m->focus({30, -50}, 3);
  auto q = m->camera();
  draw();
  auto before = m->frames;
  timer.restart();
  for (int i = 0; i < 40; i++) {
    w.console->setWorld(i % 2);
    draw();
    auto c = i % 2 ? q : p;
    if (c.center != m->camera().center || c.zoom != m->camera().zoom ||
        m->uploads() != 1)
      throw QString("cache regression");
  }
  out << "40 switches avg ms " << timer.nsecsElapsed() / 4e7
      << " upload batches " << m->uploads() << " frames " << m->frames - before
      << "\n";
  if (m->frames - before < 40)
    throw QString("missing frame");
  m->reset();
  w.setFixedSize(620, 870);
  snap("narrow");
  w.console->setWorld(false);
  m->reset();
  w.setFixedSize(1500, 630);
  snap("wide");
}
int main(int argc, char **argv) {
  QSurfaceFormat fmt;
  fmt.setVersion(3, 3);
  fmt.setProfile(QSurfaceFormat::CoreProfile);
  fmt.setSamples(4);
  QSurfaceFormat::setDefaultFormat(fmt);
  QApplication app(argc, argv);
  auto uiFont = app.font();
  uiFont.setStyleStrategy(QFont::NoSubpixelAntialias);
  app.setFont(uiFont);
  app.setOrganizationName("Borelis");
  app.setApplicationName("BorelisMap");
  app.setApplicationVersion(BORELIS_VERSION);
  auto dir = app.applicationDirPath();
  qputenv("PROJ_DATA", (dir + "/share/proj").toUtf8());
  qputenv("GDAL_DATA", (dir + "/share/gdal").toUtf8());
  qputenv("PROJ_NETWORK", "OFF");
  GDALAllRegister();
  auto args = app.arguments();
  bool test = args.contains("--test") || args.contains("--test-dial"),
       shots = args.contains("--capture");
  QFile log(dir + (args.contains("--test-dial") ? "/dial-tests.log"
                   : test                       ? "/tests.log"
                                                : "/capture.log"));
  if (test || shots)
    log.open(QIODevice::WriteOnly);
  QTextStream out(&log);
  try {
    if (test) {
#ifdef BORELIS_TESTS
      if (args.contains("--test-dial")) {
        dialTests();
        out << "PASS dial\n";
        return 0;
      }
#endif
      geometryTests();
      iceTests();
      out << "PASS\n";
      return 0;
    }
    QTemporaryDir sandbox;
    if (shots && !sandbox.isValid())
      throw QString("无法创建测试目录");
    Window w(shots ? sandbox.filePath("temporary.sqlite")
                   : Store::defaultPath());
    w.show();
    app.processEvents();
    if (!w.map->isValid())
      throw QString("无法创建 OpenGL 3.3 上下文，请检查显卡驱动");
    if (!w.map->failure.isEmpty())
      throw w.map->failure;
    if (args.contains("--ship-demo"))
      w.console->deck->sample(true);
    if (shots) {
      if (args.contains("--ice") || args.contains("--offline")) {
        w.updateIce(args.contains("--offline"));
        QElapsedTimer watch;
        watch.start();
        while (w.checking && watch.elapsed() < 120000) {
          app.processEvents();
          QThread::msleep(10);
        }
        out << w.iceStatus << " " << w.iceDetail << "\n";
        if (!w.ice || w.checking)
          throw QString("ice unavailable");
        out << w.ice->info << "\n";
      }
      auto folder = args.value(args.indexOf("--capture") + 1, "shots");
      capture(w, folder, out);
#ifdef BORELIS_TESTS
      if (args.contains("--exercise") || args.contains("--matrix")) {
        w.setFixedSize(1600, 900);
        w.console->setWorld(false);
        w.map->reset();
        app.processEvents();
        if (args.contains("--history-date")) {
          auto day = QDate::fromString(
              args.value(args.indexOf("--history-date") + 1), Qt::ISODate);
          if (!day.isValid())
            throw QString("Invalid history date");
          auto latest = w.ice;
          w.loadHistory(day);
          QElapsedTimer timeout;
          timeout.start();
          while (w.loadingHistory && timeout.elapsed() < 90000)
            app.processEvents(QEventLoop::WaitForMoreEvents, 25);
          if (!w.historic || w.map->iceData()->iceDate != day)
            throw QString("Historical download failed ") + w.iceDetail;
          out << "USNIC " << day.toString(Qt::ISODate) << " " << w.iceTip
              << Qt::endl;
          app.processEvents();
          w.grab().save(folder + "/archive.png");
          w.console->activate(Command::Latest);
          if (w.historic || w.map->iceData() != latest || w.map->historicalIce)
            throw QString("restore latest");
        }
        if (args.contains("--exercise"))
          exercise(*w.scene, folder, out);
        exerciseConsole(*w.console, *w.scene, folder, out);
      }
#endif
      return 0;
    }
    QSettings settings;
    QString path = settings.value("path").toString();
    if (args.size() > 1 && !args[1].startsWith("--"))
      w.open(args[1]);
    else if (QFile::exists(path))
      w.open(path, settings.value("crs").toString());
    else
      w.open(findSource());
    w.updateIce(w.offlineMode);
    return app.exec();
  } catch (const QString &e) {
    if (test || shots)
      out << e;
    else
      QMessageBox::critical(nullptr, "BorelisMap", e);
    return 1;
  }
}
