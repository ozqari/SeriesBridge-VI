// Qt launcher shell bound to the portable AppModel.

#include "MainWindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDirIterator>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTextBrowser>
#include <QTextEdit>
#include <QStatusBar>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>
#include <cstdio>

#include "sb/title.h"
#include "sb/router.h"

namespace {

bool is_self_binary(const QString& name) {
  const QString l = name.toLower();
  return l.startsWith("sb_gui") || l.startsWith("sb_launcher") ||
         l.startsWith("sb_runtime") || l.startsWith("pe_inspect") ||
         l.startsWith("shader_scan");
}

bool is_exe_name(const QString& name) {
  return name.toLower().endsWith(".exe");
}

QString base_name_of(const QString& rel) {
  const int i = rel.lastIndexOf('/');
  return i < 0 ? rel : rel.mid(i + 1);
}

// Router action ("stub", "hle", ...) -> Compat-tab label.
QString compat_action_name(const QString& lower) {
  if (lower == "hle") return "Hle";
  if (lower == "system") return "System";
  if (lower == "stub") return "Stub";
  return "Unsupported";
}

sb::gui::LogFilter current_filter(QCheckBox* i, QCheckBox* w, QCheckBox* e,
                                  QLineEdit* q) {
  sb::gui::LogFilter f;
  f.show_info = i->isChecked();
  f.show_warn = w->isChecked();
  f.show_error = e->isChecked();
  f.query = q->text().toStdString();
  return f;
}

const char* level_tag(sb::gui::Level l) {
  switch (l) {
    case sb::gui::Level::Info: return "info";
    case sb::gui::Level::Warn: return "warn";
    case sb::gui::Level::Error: return "error";
  }
  return "info";
}

}  // namespace

ScanWorker::ScanWorker(QString root, QObject* parent)
    : QObject(parent), root_(std::move(root)) {}

void ScanWorker::requestCancel() { cancel_.store(true); }

void ScanWorker::run() {
  QDir root(root_);
  constexpr std::uint64_t kCap = 500000;
  bool capped = false;
  // Pass 1 (read-only): count entries so pass 2 can report real totals.
  std::uint64_t total = 0;
  {
    QDirIterator it(root_, QDir::Files, QDirIterator::Subdirectories);
    std::uint64_t tick = 0;
    while (it.hasNext()) {
      it.next();
      if (it.fileInfo().isSymLink()) continue;
      ++total;
      if ((++tick % 2000) == 0) {
        if (cancel_.load()) {
          emit finished(false, "cancelled", 0, 0, "", "", "", {});
          return;
        }
        emit progress(total, 0);  // still counting
      }
      if (total >= kCap) {
        capped = true;
        break;
      }
    }
  }
  if (cancel_.load()) {
    emit finished(false, "cancelled", 0, 0, "", "", "", {});
    return;
  }
  emit progress(0, total);  // totals known from here on
  // Pass 2 (read-only): sum sizes with determinate progress. The same walk
  // also streams shader-candidate relative paths (suffix + size rule in
  // sb_gui_core, capped) so the Shaders tab fills live with no second walk.
  std::uint64_t files = 0, bytes = 0, shader_streamed = 0;
  {
    QDirIterator it(root_, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
      it.next();
      const QFileInfo& fi = it.fileInfo();
      if (fi.isSymLink()) continue;
      ++files;
      const std::uint64_t size =
          static_cast<std::uint64_t>(fi.size() < 0 ? 0 : fi.size());
      bytes += size;
      if (shader_streamed < 256) {
        const QString rel = root.relativeFilePath(it.filePath());
        if (sb::gui::is_shader_candidate_name(rel.toStdString(), size)) {
          ++shader_streamed;
          emit shaderFound(rel);
        }
      }
      if (cancel_.load()) {
        emit finished(false, "cancelled", files, bytes, "", "", "", {});
        return;
      }
      if ((files % 1000) == 0) emit progress(files, total);
      if (files >= total) break;  // pass 1 already capped the walk
    }
  }
  // Top-level + depth-2 exe candidates (relative names).
  std::vector<std::string> top, deep;
  const QStringList top_files =
      root.entryList(QDir::Files | QDir::Readable, QDir::Name);
  for (const auto& f : top_files) {
    if (!is_exe_name(f) || is_self_binary(f)) continue;
    top.push_back(f.toStdString());
  }
  const QStringList subs = root.entryList(
      QDir::Dirs | QDir::NoDotAndDot | QDir::Readable, QDir::Name);
  for (const auto& sub : subs) {
    QDir d(root.filePath(sub));
    for (const auto& f :
         d.entryList(QDir::Files | QDir::Readable, QDir::Name)) {
      if (!is_exe_name(f) || is_self_binary(f)) continue;
      deep.push_back((sub + "/" + f).toStdString());
    }
  }
  // MicrosoftGame.config (read-only): display name + config-listed exes.
  QString display, identity, exe;
  std::string note;
  QFile cfg(root.filePath("MicrosoftGame.config"));
  if (cfg.exists()) {
    if (cfg.open(QIODevice::ReadOnly)) {
      const QByteArray raw = cfg.readAll();
      cfg.close();
      auto decoded = sb::title::decode_game_config(
          reinterpret_cast<const std::uint8_t*>(raw.constData()),
          static_cast<std::size_t>(raw.size()));
      if (decoded.has_value()) {
        auto dn = sb::title::display_name_from_config(decoded.value());
        if (dn.has_value()) display = QString::fromStdString(dn.value());
        auto parsed = sb::title::read_game_config(decoded.value());
        if (parsed.second.has_value())
          identity = QString::fromStdString(parsed.second.value());
        if (!parsed.first.empty()) {
          // Match config names against candidates (exact, then basename).
          std::vector<std::string> existing = top;
          existing.insert(existing.end(), deep.begin(), deep.end());
          auto pick = sb::title::decide_config_exe(
              root_.toStdString(), parsed.first, existing);
          if (!pick.ok) {
            // Basename fallback: config usually names "game.exe" while the
            // file sits one level down.
            std::vector<std::string> bases;
            bases.reserve(existing.size());
            for (const auto& c : existing)
              bases.push_back(base_name_of(QString::fromStdString(c))
                                  .toStdString());
            pick = sb::title::decide_config_exe(root_.toStdString(),
                                                parsed.first, bases);
            if (pick.ok) {
              for (const auto& c : existing) {
                if (base_name_of(QString::fromStdString(c)).toStdString() ==
                    pick.exe) {
                  pick.exe = c;
                  break;
                }
              }
            }
          }
          if (pick.ok) {
            exe = QString::fromStdString(pick.exe);
          } else {
            emit finished(false, QString::fromStdString(pick.error), files,
                          bytes, "", display, identity, {});
            return;
          }
        }
      } else {
        note = "MicrosoftGame.config did not decode; fell back to exe scan";
      }
    } else {
      note = "MicrosoftGame.config unreadable; fell back to exe scan";
    }
  }
  if (exe.isEmpty()) {
    auto pick = sb::title::decide_pick(root_.toStdString(), top, deep);
    if (pick.ok) {
      exe = QString::fromStdString(pick.exe);
    } else {
      emit finished(false, QString::fromStdString(pick.error), files, bytes,
                    "", display, identity, {});
      return;
    }
  }
  // Embedded "*.dll" names in the picked exe (first 8 MiB, read-only),
  // routed through the observed sb_hle table: module-presence hint only.
  QStringList stubMods;
  {
    QFile bin(root.filePath(exe));
    if (bin.open(QIODevice::ReadOnly)) {
      const QByteArray raw = bin.read(8 << 20);
      bin.close();
      // Portable extractor lives in sb_gui_core so it stays unit-tested.
      const std::vector<std::string> names = sb::gui::extract_dll_names(
          reinterpret_cast<const std::uint8_t*>(raw.constData()),
          static_cast<std::size_t>(raw.size()));
      const sb::hle::Router router = sb::hle::Router::with_xcl_observed_table();
      for (const auto& name : names) {
        const sb::hle::Action a = router.route(name, "");
        stubMods.push_back(
            QString::fromStdString(name) + "|" +
            compat_action_name(
                QString::fromStdString(sb::hle::to_string(a))));
        if (stubMods.size() >= 32) break;
      }
    }
  }
  if (capped && note.empty()) note = "file walk capped at 500k entries";
  if (!note.empty())
    emit finished(true, QString::fromStdString(note), files, bytes, exe,
                  display, identity, stubMods);
  else
    emit finished(true, "", files, bytes, exe, display, identity, stubMods);
}

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
  setWindowTitle("SeriesBridge — research launcher");
  resize(1100, 720);

  auto* central = new QWidget(this);
  setCentralWidget(central);
  auto* root = new QVBoxLayout(central);

  tabs_ = new QTabWidget(this);
  root->addWidget(tabs_, 1);

  buildHomeTab();
  buildLibraryTab();
  buildGraphicsTab();
  buildMemoryTab();
  buildShadersTab();
  buildCompatTab();
  buildLogsTab();
  buildDocsTab();

  connect(tabs_, &QTabWidget::currentChanged, this,
          &MainWindow::onTabChanged);

  statusLabel_ = new QLabel("not started", this);
  statusBar()->addWidget(statusLabel_, 1);

  // Chunked prepare driver: UI-thread ticks only; each tick labels a few
  // rows through the portable step API (measured progress, pausable).
  prepareTimer_ = new QTimer(this);
  prepareTimer_->setInterval(30);
  connect(prepareTimer_, &QTimer::timeout, this,
          &MainWindow::onPrepareTick);

  model_.append_log(sb::gui::Level::Info, "launcher started");
  refreshHome();
  refreshLibrary();
  refreshGraphics();
  refreshMemory();
  refreshShaders();
  refreshCompat();
  refreshLogs();
  refreshDocs();
  refreshStatus();
}

MainWindow::~MainWindow() {
  if (prepareTimer_ != nullptr) prepareTimer_->stop();
  stopScanThread();
}

void MainWindow::stopScanThread() {
  if (scanWorker_ != nullptr) scanWorker_->requestCancel();
  if (scanThread_ != nullptr) {
    scanThread_->quit();
    scanThread_->wait();
    delete scanThread_;
    scanThread_ = nullptr;
  }
  scanWorker_ = nullptr;
  if (scanCancelBtn_ != nullptr) scanCancelBtn_->setEnabled(false);
}

// ---- Home: session status + settings + diagnostics export ----

void MainWindow::buildHomeTab() {
  auto* w = new QWidget();
  auto* lay = new QVBoxLayout(w);
  homeStatus_ = new QLabel("Status: not started");
  homeStatus_->setWordWrap(true);
  lay->addWidget(homeStatus_);
  auto* hint = new QLabel(
      "SeriesBridge launcher (native shell). Game folders stay read-only; "
      "reports go to the data root. No title boots here yet.");
  hint->setWordWrap(true);
  lay->addWidget(hint);

  auto* grid = new QWidget();
  auto* g = new QVBoxLayout(grid);
  dataRootEdit_ = new QLineEdit(
      QString::fromStdString(model_.settings().data_root));
  presentBox_ = new QComboBox();
  presentBox_->addItems({"on", "off"});
  frameCapSpin_ = new QSpinBox();
  frameCapSpin_->setRange(0, 1000000);
  frameCapSpin_->setValue(0);
  frameCapSpin_->setSpecialValueText("uncapped");
  auto* apply = new QPushButton("Apply settings");
  connect(apply, &QPushButton::clicked, this, &MainWindow::onApplySettings);
  settingsIssues_ = new QLabel();
  settingsIssues_->setWordWrap(true);
  g->addWidget(settingsIssues_);
  g->addWidget(new QLabel("Data root (reports/caches go here):"));
  g->addWidget(dataRootEdit_);
  g->addWidget(new QLabel("Present:"));
  g->addWidget(presentBox_);
  g->addWidget(new QLabel("Frame cap (microseconds, 0 = uncapped):"));
  g->addWidget(frameCapSpin_);
  g->addWidget(apply);
  lay->addWidget(grid);

  auto* exp = new QPushButton("Export diagnostics");
  connect(exp, &QPushButton::clicked, this, &MainWindow::onExportDiag);
  lay->addWidget(exp);
  auto* cfgRow = new QWidget();
  auto* cfgLay = new QHBoxLayout(cfgRow);
  auto* saveCfg = new QPushButton("Save config...");
  auto* loadCfg = new QPushButton("Load config...");
  connect(saveCfg, &QPushButton::clicked, this, &MainWindow::onSaveConfig);
  connect(loadCfg, &QPushButton::clicked, this, &MainWindow::onLoadConfig);
  cfgLay->addWidget(saveCfg);
  cfgLay->addWidget(loadCfg);
  lay->addWidget(cfgRow);
  diagView_ = new QTextEdit();
  diagView_->setReadOnly(true);
  lay->addWidget(diagView_, 1);
  tabs_->addTab(w, "Home");
}

// ---- Library: title list + read-only scan on a worker thread ----

void MainWindow::buildLibraryTab() {
  auto* w = new QWidget();
  auto* lay = new QHBoxLayout(w);
  auto* left = new QVBoxLayout();
  titleList_ = new QListWidget(w);
  left->addWidget(titleList_, 1);
  scanBar_ = new QProgressBar(w);
  scanBar_->setRange(0, 1);
  scanBar_->setValue(0);
  left->addWidget(scanBar_);
  scanLabel_ = new QLabel("Idle.");
  left->addWidget(scanLabel_);
  lay->addLayout(left, 1);
  auto* btns = new QVBoxLayout();
  auto* add = new QPushButton("Add title folder…");
  auto* scan = new QPushButton("Scan selected");
  auto* cancel = new QPushButton("Cancel scan");
  auto* remove = new QPushButton("Remove selected");
  connect(add, &QPushButton::clicked, this, &MainWindow::onAddTitle);
  connect(scan, &QPushButton::clicked, this, &MainWindow::onScanSelected);
  connect(cancel, &QPushButton::clicked, this, &MainWindow::onCancelScan);
  connect(remove, &QPushButton::clicked, this, &MainWindow::onRemoveTitle);
  btns->addWidget(add);
  btns->addWidget(scan);
  btns->addWidget(cancel);
  btns->addWidget(remove);
  scanCancelBtn_ = cancel;
  scanCancelBtn_->setEnabled(false);
  btns->addStretch(1);
  lay->addLayout(btns);
  tabs_->addTab(w, "Library");
}

// ---- Graphics: render/output extents + FSR preset ----

void MainWindow::buildGraphicsTab() {
  auto* w = new QWidget();
  auto* lay = new QVBoxLayout(w);
  auto* hint = new QLabel(
      "Render vs output resolution are separate settings. FSR presets follow "
      "the AMD FSR page (1.30x / 1.50x / 1.70x / 2.00x); Off is the honest "
      "bilinear fallback with no ratio check.");
  hint->setWordWrap(true);
  lay->addWidget(hint);
  auto* row = new QHBoxLayout();
  renderW_ = new QSpinBox();
  renderH_ = new QSpinBox();
  outputW_ = new QSpinBox();
  outputH_ = new QSpinBox();
  for (auto* s : {renderW_, renderH_, outputW_, outputH_}) {
    s->setRange(1, 16384);
  }
  renderW_->setValue(1280);
  renderH_->setValue(720);
  outputW_->setValue(1920);
  outputH_->setValue(1080);
  presetBox_ = new QComboBox();
  presetBox_->addItems({"Off (bilinear fallback)", "Ultra Quality (1.30x)",
                        "Quality (1.50x)", "Balanced (1.70x)",
                        "Performance (2.00x)"});
  presetBox_->setCurrentIndex(2);
  row->addWidget(new QLabel("Render WxH:"));
  row->addWidget(renderW_);
  row->addWidget(renderH_);
  row->addWidget(new QLabel("Output WxH:"));
  row->addWidget(outputW_);
  row->addWidget(outputH_);
  row->addWidget(new QLabel("Preset:"));
  row->addWidget(presetBox_);
  lay->addLayout(row);
  auto* apply = new QPushButton("Apply graphics config");
  connect(apply, &QPushButton::clicked, this, &MainWindow::onApplyGraphics);
  lay->addWidget(apply);
  gfxSummary_ = new QLabel();
  gfxIssues_ = new QLabel();
  gfxIssues_->setWordWrap(true);
  lay->addWidget(gfxSummary_);
  lay->addWidget(gfxIssues_);
  // Display section (Resolution doc sections 9/14): window/output are
  // distinct; 0 is symbolic (window auto-follows output, output native
  // means the assumed monitor mode until the backend enumerates).
  auto* dhint = new QLabel(
      "Display: window/output are distinct; 0 follows output/native. "
      "Exclusive is fallible; risky changes revert after the timer. "
      "Dynamic resolution is a later milestone (fixed modes only).");
  dhint->setWordWrap(true);
  lay->addWidget(dhint);
  auto* drow = new QHBoxLayout();
  windowModeBox_ = new QComboBox();
  windowModeBox_->addItems({"Windowed", "Borderless", "Exclusive"});
  windowModeBox_->setCurrentIndex(1);
  windowW_ = new QSpinBox();
  windowH_ = new QSpinBox();
  windowW_->setRange(0, 16384);
  windowH_->setRange(0, 16384);
  windowW_->setSpecialValueText("auto");
  windowH_->setSpecialValueText("auto");
  aspectBox_ = new QComboBox();
  aspectBox_->addItems({"Preserve", "Stretch", "Center"});
  upscalerBox_ = new QComboBox();
  upscalerBox_->addItems({"Auto", "Off", "Spatial"});
  drow->addWidget(new QLabel("Window mode:"));
  drow->addWidget(windowModeBox_);
  drow->addWidget(new QLabel("Window WxH (0=auto):"));
  drow->addWidget(windowW_);
  drow->addWidget(windowH_);
  drow->addWidget(new QLabel("Aspect:"));
  drow->addWidget(aspectBox_);
  drow->addWidget(new QLabel("Upscaler:"));
  drow->addWidget(upscalerBox_);
  lay->addLayout(drow);
  auto* drow2 = new QHBoxLayout();
  vsyncCheck_ = new QCheckBox("VSync");
  vsyncCheck_->setChecked(true);
  refreshNumSpin_ = new QSpinBox();
  refreshDenSpin_ = new QSpinBox();
  refreshNumSpin_->setRange(0, 1000000);
  refreshDenSpin_->setRange(0, 1000000);
  refreshNumSpin_->setSpecialValueText("auto");
  refreshDenSpin_->setSpecialValueText("auto");
  revertSpin_ = new QSpinBox();
  revertSpin_->setRange(0, 120);
  revertSpin_->setValue(15);
  revertSpin_->setSuffix(" s revert");
  fallbackEdit_ = new QLineEdit("borderless_native");
  uiScaleSpin_ = new QDoubleSpinBox();
  uiScaleSpin_->setRange(0.5, 4.0);
  uiScaleSpin_->setSingleStep(0.25);
  uiScaleSpin_->setValue(1.0);
  dynamicCheck_ = new QCheckBox("Dynamic resolution (later milestone)");
  drow2->addWidget(vsyncCheck_);
  drow2->addWidget(new QLabel("Refresh num/den (0/0=auto):"));
  drow2->addWidget(refreshNumSpin_);
  drow2->addWidget(refreshDenSpin_);
  drow2->addWidget(revertSpin_);
  drow2->addWidget(new QLabel("Fallback:"));
  drow2->addWidget(fallbackEdit_);
  drow2->addWidget(new QLabel("UI scale:"));
  drow2->addWidget(uiScaleSpin_);
  drow2->addWidget(dynamicCheck_);
  lay->addLayout(drow2);
  auto* dapply = new QPushButton("Apply display config");
  connect(dapply, &QPushButton::clicked, this, &MainWindow::onApplyDisplay);
  lay->addWidget(dapply);
  displayIssues_ = new QLabel();
  displayNotes_ = new QLabel();
  effectiveLine_ = new QLabel();
  displayIssues_->setWordWrap(true);
  displayNotes_->setWordWrap(true);
  effectiveLine_->setWordWrap(true);
  lay->addWidget(displayIssues_);
  lay->addWidget(displayNotes_);
  lay->addWidget(effectiveLine_);
  // Per-title overrides + reset (README/AGENTS profile + reset rules).
  auto* prow = new QHBoxLayout();
  auto* saveProfile = new QPushButton("Save as profile for selected title");
  auto* clearProfile = new QPushButton("Clear selected title profile");
  auto* resetPanels = new QPushButton("Reset graphics/display to defaults");
  connect(saveProfile, &QPushButton::clicked, this,
          &MainWindow::onSaveTitleProfile);
  connect(clearProfile, &QPushButton::clicked, this,
          &MainWindow::onClearTitleProfile);
  connect(resetPanels, &QPushButton::clicked, this,
          &MainWindow::onResetPanels);
  prow->addWidget(saveProfile);
  prow->addWidget(clearProfile);
  prow->addWidget(resetPanels);
  lay->addLayout(prow);
  profileLabel_ = new QLabel();
  profileLabel_->setWordWrap(true);
  lay->addWidget(profileLabel_);
  lay->addStretch(1);
  tabs_->addTab(w, "Graphics");
}

// ---- Memory: UMA windows + budget readouts ----

void MainWindow::buildMemoryTab() {
  auto* w = new QWidget();
  auto* lay = new QVBoxLayout(w);
  auto* hint = new QLabel(
      "Guest pages + UMA windows + budget policy (sb_guest / sb_uma / "
      "sb_budget). Values here are the portable model's snapshot; the DXGI "
      "sampler and D3D12 backing land with the native backend.");
  hint->setWordWrap(true);
  lay->addWidget(hint);
  auto* row = new QHBoxLayout();
  committedSpin_ = new QSpinBox();
  committedSpin_->setRange(0, 1048576);
  committedSpin_->setSuffix(" MiB committed");
  totalSpin_ = new QSpinBox();
  totalSpin_->setRange(1, 1048576);
  totalSpin_->setValue(16384);
  totalSpin_->setSuffix(" MiB total");
  windowsBox_ = new QComboBox();
  windowsBox_->addItems({"4", "8", "16"});
  heapCheck_ = new QCheckBox("heap-backed windows (needed for 8/16)");
  umaCheck_ = new QCheckBox("UMA single pool (unchecked = discrete two pools)");
  umaCheck_->setChecked(true);
  budgetSpin_ = new QSpinBox();
  budgetSpin_->setRange(0, 1048576);
  budgetSpin_->setSpecialValueText("budget unknown");
  budgetSpin_->setSuffix(" MiB budget");
  usageSpin_ = new QSpinBox();
  usageSpin_->setRange(0, 1048576);
  usageSpin_->setSuffix(" MiB usage");
  nonLocalBudgetSpin_ = new QSpinBox();
  nonLocalBudgetSpin_->setRange(0, 1048576);
  nonLocalBudgetSpin_->setSpecialValueText("non-local unknown");
  nonLocalBudgetSpin_->setSuffix(" MiB non-local budget");
  nonLocalUsageSpin_ = new QSpinBox();
  nonLocalUsageSpin_->setRange(0, 1048576);
  nonLocalUsageSpin_->setSuffix(" MiB non-local usage");
  pressureValue_ = new QLabel("pressure: — (derived on Apply)");
  feedSummary_ = new QLabel();
  feedSummary_->setWordWrap(true);
  umaBaseEdit_ = new QLineEdit("0");
  umaBaseEdit_->setPlaceholderText("UMA base, hex (0x100000000) or decimal");
  row->addWidget(committedSpin_);
  row->addWidget(totalSpin_);
  row->addWidget(new QLabel("Windows:"));
  row->addWidget(windowsBox_);
  row->addWidget(heapCheck_);
  lay->addLayout(row);
  lay->addWidget(umaCheck_);
  auto* row2 = new QHBoxLayout();
  row2->addWidget(budgetSpin_);
  row2->addWidget(usageSpin_);
  row2->addWidget(pressureValue_);
  lay->addLayout(row2);
  auto* row2b = new QHBoxLayout();
  row2b->addWidget(nonLocalBudgetSpin_);
  row2b->addWidget(nonLocalUsageSpin_);
  row2b->addWidget(feedSummary_, 1);
  lay->addLayout(row2b);
  connect(umaCheck_, &QCheckBox::toggled, this, [this](bool uma) {
    nonLocalBudgetSpin_->setEnabled(!uma);
    nonLocalUsageSpin_->setEnabled(!uma);
  });
  nonLocalBudgetSpin_->setEnabled(false);
  nonLocalUsageSpin_->setEnabled(false);
  auto* row3 = new QHBoxLayout();
  row3->addWidget(new QLabel("UMA base:"));
  row3->addWidget(umaBaseEdit_, 1);
  lay->addLayout(row3);
  umaIssues_ = new QLabel();
  umaIssues_->setWordWrap(true);
  lay->addWidget(umaIssues_);
  auto* apply = new QPushButton("Apply memory snapshot");
  connect(apply, &QPushButton::clicked, this, &MainWindow::onApplyMemory);
  lay->addWidget(apply);
  memSummary_ = new QLabel();
  memIssues_ = new QLabel();
  memIssues_->setWordWrap(true);
  lay->addWidget(memSummary_);
  lay->addWidget(memIssues_);
  lay->addStretch(1);
  tabs_->addTab(w, "Memory");
}

// ---- Shaders: synthetic prep queue over the portable job model ----

void MainWindow::buildShadersTab() {
  auto* w = new QWidget();
  auto* lay = new QVBoxLayout(w);
  auto* hint = new QLabel(
      "Shader preparation queue. Real blob rows come from \"Import title "
      "shaders\" (DXBC/RDNA2 sniff over small shader files, read-only); "
      "synthetic rows queue unlabeled. \"Prepare\" labels 8 rows per 30 ms "
      "tick with FNV-1a64 demo keys (non-crypto identifiers — production "
      "needs a hash over source + translator + DXC) and the bar shows "
      "measured labeled/total progress; \"Pause\" gates preparation while "
      "row intake stays open. The RDNA2 decoder + DXC land with the "
      "backend.");
  hint->setWordWrap(true);
  lay->addWidget(hint);
  auto* row = new QHBoxLayout();
  auto* imp = new QPushButton("Import title shaders…");
  auto* s24 = new QPushButton("Queue 24 synthetic");
  auto* s96 = new QPushButton("Queue 96 synthetic");
  auto* prep = new QPushButton("Prepare (chunked)");
  auto* pause = new QPushButton("Pause prepare");
  pause->setEnabled(false);
  auto* cancel = new QPushButton("Cancel job");
  connect(imp, &QPushButton::clicked, this, &MainWindow::onShaderImport);
  connect(s24, &QPushButton::clicked, this,
          [this]() { onShaderScan(24); });
  connect(s96, &QPushButton::clicked, this,
          [this]() { onShaderScan(96); });
  connect(prep, &QPushButton::clicked, this, &MainWindow::onShaderPrepare);
  connect(pause, &QPushButton::clicked, this, &MainWindow::onPausePrepare);
  connect(cancel, &QPushButton::clicked, this, &MainWindow::onShaderCancel);
  row->addWidget(imp);
  row->addWidget(s24);
  row->addWidget(s96);
  row->addWidget(prep);
  row->addWidget(pause);
  row->addWidget(cancel);
  lay->addLayout(row);
  preparePauseBtn_ = pause;
  shaderBar_ = new QProgressBar();
  shaderBar_->setRange(0, 1);
  shaderBar_->setValue(0);
  lay->addWidget(shaderBar_);
  shaderLabel_ = new QLabel("No shader job.");
  lay->addWidget(shaderLabel_);
  shaderSummary_ = new QLabel();
  shaderSummary_->setWordWrap(true);
  lay->addWidget(shaderSummary_);
  shaderTable_ = new QTableWidget(0, 7);
  shaderTable_->setHorizontalHeaderLabels(
      {"ID", "Stage", "Status", "Cache key", "ms", "Kind", "Bytes"});
  shaderTable_->setEditTriggers(QTableWidget::NoEditTriggers);
  lay->addWidget(shaderTable_, 1);
  tabs_->addTab(w, "Shaders");
}

// ---- Compat: stub hits + frame/dstorage lines ----

void MainWindow::buildCompatTab() {
  auto* w = new QWidget();
  auto* lay = new QVBoxLayout(w);
  auto* hint = new QLabel(
      "Compatibility: HLE stub log, frame clock, DirectStorage shapes "
      "(sb_hle / sb_stubdb / sb_frame / sb_dstorage). Stub rows come from "
      "routing the scanned exe's embedded *.dll names through the observed "
      "sb_hle table — a module-presence hint, never proof (same caveat as "
      "the web shell's \"Seen?\" column). The lines below are the portable "
      "summaries.");
  hint->setWordWrap(true);
  lay->addWidget(hint);
  stubTable_ = new QTableWidget(0, 4);
  stubTable_->setHorizontalHeaderLabels(
      {"Module", "Function", "Action", "Hits"});
  stubTable_->setEditTriggers(QTableWidget::NoEditTriggers);
  lay->addWidget(stubTable_, 1);
  frameEdit_ = new QLineEdit("60 Hz (16667 us)");
  dstorageEdit_ = new QLineEdit(
      QString::fromStdString(sb::gui::dstorage_line_for(128, 0, false)));
  auto* qrow = new QHBoxLayout();
  dstorageCapSpin_ = new QSpinBox();
  dstorageCapSpin_->setRange(0, 70000);
  dstorageCapSpin_->setValue(128);
  dstorageCapSpin_->setSuffix(" cap");
  dstoragePriSpin_ = new QSpinBox();
  dstoragePriSpin_->setRange(-1, 2);
  dstoragePriSpin_->setValue(0);
  dstoragePriSpin_->setPrefix("pri ");
  dstorageMemCheck_ = new QCheckBox("memory queue");
  auto* derive = new QPushButton("Derive line from spec");
  qrow->addWidget(dstorageCapSpin_);
  qrow->addWidget(dstoragePriSpin_);
  qrow->addWidget(dstorageMemCheck_);
  qrow->addWidget(derive);
  connect(derive, &QPushButton::clicked, this, [this]() {
    const std::uint32_t cap =
        static_cast<std::uint32_t>(dstorageCapSpin_->value());
    const std::int8_t pri =
        static_cast<std::int8_t>(dstoragePriSpin_->value());
    const bool mem = dstorageMemCheck_->isChecked();
    dstorageEdit_->setText(
        QString::fromStdString(sb::gui::dstorage_line_for(cap, pri, mem)));
    const auto errs = sb::gui::validate_dstorage_spec(cap, pri, mem);
    if (errs.empty()) {
      model_.append_log(sb::gui::Level::Info,
                        "dstorage spec: " + dstorageEdit_->text().toStdString());
    } else {
      std::string msg = "dstorage spec issues:";
      for (const auto& e : errs) msg += " [" + e + "]";
      model_.append_log(sb::gui::Level::Warn, msg);
    }
    refreshCompat();
    refreshLogs();
  });
  auto* apply = new QPushButton("Apply frame/dstorage lines");
  connect(apply, &QPushButton::clicked, this, &MainWindow::onApplyCompat);
  lay->addWidget(new QLabel("Frame clock line:"));
  lay->addWidget(frameEdit_);
  lay->addWidget(new QLabel("DirectStorage line:"));
  lay->addWidget(dstorageEdit_);
  lay->addLayout(qrow);
  lay->addWidget(apply);
  compatSummary_ = new QLabel();
  compatSummary_->setWordWrap(true);
  lay->addWidget(compatSummary_);
  compatIssues_ = new QLabel();
  compatIssues_->setWordWrap(true);
  lay->addWidget(compatIssues_);
  tabs_->addTab(w, "Compat");
}

// ---- Logs: level mask + substring search over the 512-line feed ----

void MainWindow::buildLogsTab() {
  auto* w = new QWidget();
  auto* lay = new QVBoxLayout(w);
  auto* row = new QHBoxLayout();
  infoCheck_ = new QCheckBox("info");
  warnCheck_ = new QCheckBox("warn");
  errorCheck_ = new QCheckBox("error");
  infoCheck_->setChecked(true);
  warnCheck_->setChecked(true);
  errorCheck_->setChecked(true);
  logSearch_ = new QLineEdit();
  logSearch_->setPlaceholderText("search (case-insensitive)…");
  auto* clear = new QPushButton("Clear");
  connect(clear, &QPushButton::clicked, this, &MainWindow::onClearLogs);
  connect(infoCheck_, &QCheckBox::toggled, this,
          &MainWindow::onLogFilterChanged);
  connect(warnCheck_, &QCheckBox::toggled, this,
          &MainWindow::onLogFilterChanged);
  connect(errorCheck_, &QCheckBox::toggled, this,
          &MainWindow::onLogFilterChanged);
  connect(logSearch_, &QLineEdit::textChanged, this,
          &MainWindow::onLogFilterChanged);
  row->addWidget(infoCheck_);
  row->addWidget(warnCheck_);
  row->addWidget(errorCheck_);
  row->addWidget(logSearch_, 1);
  row->addWidget(clear);
  lay->addLayout(row);
  logView_ = new QTextEdit(w);
  logView_->setReadOnly(true);
  lay->addWidget(logView_, 1);
  tabs_->addTab(w, "Logs");
}

// ---- Docs: six topic pages mirroring the web Docs tab ----

void MainWindow::buildDocsTab() {
  auto* w = new QWidget();
  auto* lay = new QHBoxLayout(w);
  docList_ = new QListWidget(w);
  docView_ = new QTextBrowser(w);
  docView_->setOpenExternalLinks(false);
  connect(docList_, &QListWidget::currentRowChanged, this,
          [this](int) { onDocSelected(); });
  lay->addWidget(docList_, 1);
  lay->addWidget(docView_, 2);
  tabs_->addTab(w, "Docs");
}

// ---- Slots ----

void MainWindow::onTabChanged(int index) {
  std::size_t n = 0;
  const auto* tabs = sb::gui::all_tabs(&n);
  if (index >= 0 && static_cast<std::size_t>(index) < n) {
    model_.select_tab(tabs[index]);
  }
  refreshStatus();
}

void MainWindow::onAddTitle() {
  const QString dir = QFileDialog::getExistingDirectory(
      this, "Select title folder (read-only scan)");
  if (dir.isEmpty()) return;
  sb::gui::TitleEntry e;
  e.root = dir.toStdString();
  e.name = sb::title::sanitize_title(
      dir.section('/', -1).toStdString());
  if (!model_.add_title(e)) {
    QMessageBox::information(this, "Library", "That folder is already listed.");
    return;
  }
  model_.append_log(sb::gui::Level::Info,
                    "added title: " + e.root + " (read-only)");
  refreshLibrary();
  refreshLogs();
  refreshStatus();
}

void MainWindow::onRemoveTitle() {
  auto* item = titleList_->currentItem();
  if (item == nullptr) return;
  stopScanThread();
  model_.remove_title(item->data(Qt::UserRole).toString().toStdString());
  refreshLibrary();
  refreshShaders();
  refreshCompat();
  refreshStatus();
}

void MainWindow::onScanSelected() {
  auto* item = titleList_->currentItem();
  if (item == nullptr) return;
  const std::string rootStd =
      item->data(Qt::UserRole).toString().toStdString();
  if (scanThread_ != nullptr) return;  // a scan is already running
  model_.start_scan(rootStd, 0);  // pass 1 counts; retotal lands the total
  model_.start_shader_job(rootStd, 0);  // pass 2 streams rows live via retotal
  scanRoot_ = item->data(Qt::UserRole).toString();
  scanSawTotal_ = false;
  scanBar_->setRange(0, 0);  // indeterminate while pass 1 counts
  scanLabel_->setText("Scanning (read-only)… counting files");
  refreshLibrary();
  refreshShaders();

  auto* thread = new QThread(this);
  auto* worker = new ScanWorker(item->data(Qt::UserRole).toString());
  scanWorker_ = worker;
  if (scanCancelBtn_ != nullptr) scanCancelBtn_->setEnabled(true);
  worker->moveToThread(thread);
  connect(thread, &QThread::started, worker, &ScanWorker::run);
  connect(worker, &ScanWorker::progress, this,
          &MainWindow::onScanProgress);
  connect(worker, &ScanWorker::shaderFound, this,
          &MainWindow::onShaderFound);
  connect(worker, &ScanWorker::finished, this,
          &MainWindow::onScanFinished);
  connect(worker, &ScanWorker::finished, worker, &QObject::deleteLater);
  connect(thread, &QThread::finished, thread, &QObject::deleteLater);
  scanThread_ = thread;
  thread->start();
}

void MainWindow::onCancelScan() {
  if (scanWorker_ != nullptr) {
    scanWorker_->requestCancel();
    model_.append_log(sb::gui::Level::Info, "scan cancel requested");
    scanLabel_->setText("Cancelling scan…");
  }
}

void MainWindow::onScanProgress(unsigned long long processed,
                                unsigned long long total) {
  const std::string rootStd = scanRoot_.toStdString();
  if (total == 0) {
    scanLabel_->setText(QString("Scanning (read-only)… counting (%1 files)")
                            .arg(static_cast<qulonglong>(processed)));
    return;
  }
  if (!scanSawTotal_) {
    model_.retotal_scan(rootStd, static_cast<std::uint64_t>(total));
    scanSawTotal_ = true;
    scanBar_->setRange(0, static_cast<int>(total > 0x7fffffffULL ? 0x7fffffff
                                                                 : total));
  }
  model_.update_scan(rootStd, static_cast<std::uint64_t>(processed));
  scanBar_->setValue(static_cast<int>(processed > 0x7fffffffULL ? 0x7fffffff
                                                                : processed));
  scanLabel_->setText(QString("Scanning (read-only)… %1 / %2 files")
                          .arg(static_cast<qulonglong>(processed))
                          .arg(static_cast<qulonglong>(total)));
}

void MainWindow::onShaderFound(QString relPath) {
  // Live row from the worker's pass-2 walk: grow the job total, then read
  // (capped, read-only) + analyze just this file. No-ops when the title or
  // its job is gone (removed mid-scan) — the model guards both.
  const std::string rootStd = scanRoot_.toStdString();
  if (rootStd.empty()) return;
  auto job = model_.shader_job_for(rootStd);
  if (!job.has_value() || job->done) return;
  model_.retotal_shader_job(
      rootStd, static_cast<std::uint64_t>(job->rows.size() + 1));
  const QDir dir(scanRoot_);
  QFile f(dir.filePath(relPath));
  if (!f.open(QIODevice::ReadOnly)) return;
  const QByteArray raw = f.read(16 << 20);
  f.close();
  if (model_.queue_blob_row(
          rootStd,
          sb::gui::shader_id_from_relative(relPath.toStdString()),
          reinterpret_cast<const std::uint8_t*>(raw.constData()),
          static_cast<std::size_t>(raw.size()), "?")) {
    refreshShaders();
  }
}

void MainWindow::onScanFinished(bool ok, QString error,
                                unsigned long long files,
                                unsigned long long bytes, QString exe,
                                QString displayName, QString identity,
                                QStringList stubMods) {
  auto* item = titleList_->currentItem();
  const std::string rootStd =
      item != nullptr
          ? item->data(Qt::UserRole).toString().toStdString()
          : std::string();
  scanThread_ = nullptr;  // owned by finished-signal deleteLater chain
  scanWorker_ = nullptr;
  if (scanCancelBtn_ != nullptr) scanCancelBtn_->setEnabled(false);
  scanBar_->setRange(0, 1);
  scanBar_->setValue(1);
  if (!rootStd.empty()) {
    model_.finish_scan(rootStd, ok, error.toStdString());
    model_.set_title_scan_result(rootStd,
                                 static_cast<std::uint64_t>(files),
                                 static_cast<std::uint64_t>(bytes),
                                 exe.toStdString(), "");
    if (!displayName.isEmpty() || !identity.isEmpty() || !exe.isEmpty()) {
      model_.set_title_identity(rootStd, exe.toStdString(),
                                displayName.toStdString(),
                                identity.toStdString());
      if (!identity.isEmpty())
        model_.append_log(sb::gui::Level::Info,
                          "identity: " + identity.toStdString());
      if (!displayName.isEmpty())
        model_.append_log(sb::gui::Level::Info,
                          "display: " + displayName.toStdString());
    }
    // Measured module-presence rows: embedded *.dll names routed through
    // the observed sb_hle table (hint, never proof — see Compat tab).
    if (ok && !stubMods.empty()) {
      std::vector<sb::gui::StubRecord> records;
      for (const auto& entry : stubMods) {
        const int bar = entry.indexOf('|');
        if (bar < 0) continue;
        sb::gui::StubRecord r;
        r.module = entry.left(bar).toStdString();
        r.action = entry.mid(bar + 1).toStdString();
        records.push_back(r);
      }
      model_.import_stub_records(records);
      model_.append_log(sb::gui::Level::Info,
                        "compat: " + std::to_string(records.size()) +
                            " module(s) routed from " + exe.toStdString());
    }
    if (ok) {
      // Frame line derives from the Home-tab cap via the sb_frame mirror
      // (uncapped notes itself; 120/40 Hz note the display requirement).
      model_.set_frame_line(
          sb::gui::frame_line_for_cap(model_.settings().frame_cap_us()));
      // Synthetic file-queue default, validated by the sb_dstorage mirror.
      model_.set_dstorage_line(sb::gui::dstorage_line_for(128, 0, false));
    }
    model_.append_log(ok ? sb::gui::Level::Info : sb::gui::Level::Error,
                      std::string(ok ? "scan finished: " : "scan failed: ") +
                          rootStd + " (" + std::to_string(files) +
                          " files, " +
                          sb::gui::format_bytes(static_cast<std::uint64_t>(
                              bytes)) +
                          ")" + (error.isEmpty()
                                     ? ""
                                     : " — " + error.toStdString()));
    // Shader rows already streamed live via shaderFound (no second walk,
    // only capped reads of the candidates the worker found); report them.
    if (ok) {
      auto sj = model_.shader_job_for(rootStd);
      if (sj.has_value() && !sj->rows.empty()) {
        model_.append_log(sb::gui::Level::Info,
                          "shaders streamed: " +
                              std::to_string(sj->rows.size()) +
                              " row(s) during scan for " + rootStd);
      }
    }
  }
  scanLabel_->setText(ok ? "Scan finished." : "Scan failed.");
  refreshLibrary();
  refreshCompat();
  refreshShaders();
  refreshLogs();
  refreshStatus();
}

void MainWindow::onClearLogs() {
  model_.clear_logs();
  refreshLogs();
  refreshStatus();
}

void MainWindow::onApplyGraphics() {
  static const sb::gui::FsrPreset kByIndex[] = {
      sb::gui::FsrPreset::Off,        sb::gui::FsrPreset::UltraQuality,
      sb::gui::FsrPreset::Quality,    sb::gui::FsrPreset::Balanced,
      sb::gui::FsrPreset::Performance};
  sb::gui::GraphicsConfig c;
  c.render_w = static_cast<std::uint32_t>(renderW_->value());
  c.render_h = static_cast<std::uint32_t>(renderH_->value());
  c.output_w = static_cast<std::uint32_t>(outputW_->value());
  c.output_h = static_cast<std::uint32_t>(outputH_->value());
  const int idx = presetBox_->currentIndex();
  c.preset = (idx >= 0 && idx < 5) ? kByIndex[idx]
                                   : sb::gui::FsrPreset::Quality;
  model_.set_graphics(c);
  model_.append_log(sb::gui::Level::Info,
                    "graphics: " + sb::gui::graphics_summary(c));
  refreshGraphics();
  refreshLogs();
}

void MainWindow::onApplyDisplay() {
  sb::gui::DisplayConfig d;
  static const sb::gui::WindowMode kModes[] = {
      sb::gui::WindowMode::Windowed, sb::gui::WindowMode::Borderless,
      sb::gui::WindowMode::Exclusive};
  const int mi = windowModeBox_->currentIndex();
  d.mode = (mi >= 0 && mi < 3) ? kModes[mi] : sb::gui::WindowMode::Borderless;
  d.window_w = static_cast<std::uint32_t>(windowW_->value());
  d.window_h = static_cast<std::uint32_t>(windowH_->value());
  // Shared presentation size with the Graphics spins above (both are
  // concrete here: symbolic 0/native lives in files the backend resolves).
  d.output_w = static_cast<std::uint32_t>(outputW_->value());
  d.output_h = static_cast<std::uint32_t>(outputH_->value());
  static const sb::gui::AspectPolicy kAspects[] = {
      sb::gui::AspectPolicy::Preserve, sb::gui::AspectPolicy::Stretch,
      sb::gui::AspectPolicy::Center};
  const int ai = aspectBox_->currentIndex();
  d.aspect =
      (ai >= 0 && ai < 3) ? kAspects[ai] : sb::gui::AspectPolicy::Preserve;
  static const sb::gui::Upscaler kUps[] = {sb::gui::Upscaler::Auto,
                                           sb::gui::Upscaler::Off,
                                           sb::gui::Upscaler::Spatial};
  const int ui = upscalerBox_->currentIndex();
  d.upscaler = (ui >= 0 && ui < 3) ? kUps[ui] : sb::gui::Upscaler::Auto;
  d.vsync = vsyncCheck_->isChecked();
  d.refresh_num = static_cast<std::uint32_t>(refreshNumSpin_->value());
  d.refresh_den = static_cast<std::uint32_t>(refreshDenSpin_->value());
  d.revert_seconds = static_cast<std::uint32_t>(revertSpin_->value());
  d.fallback = fallbackEdit_->text().toStdString();
  d.ui_scale = uiScaleSpin_->value();
  d.dynamic_res = dynamicCheck_->isChecked();
  d.confirm_change = true;
  model_.set_display(d);
  model_.append_log(
      sb::gui::Level::Info,
      "display: " + sb::gui::effective_display_line(model_.graphics(), d,
                                                    1920, 1080) +
          " (native assumed 1920x1080)");
  const auto errs = sb::gui::validate_display(d);
  if (!errs.empty()) {
    std::string msg = "display issues:";
    for (const auto& e : errs) msg += " [" + e + "]";
    model_.append_log(sb::gui::Level::Warn, msg);
  }
  refreshGraphics();
  refreshLogs();
}

void MainWindow::onResetPanels() {
  model_.reset_panels_to_defaults();
  model_.set_session_status("panels reset to defaults");
  model_.append_log(sb::gui::Level::Info,
                    "graphics/display/memory/settings reset to defaults "
                    "(library kept)");
  refreshHome();
  refreshGraphics();
  refreshMemory();
  refreshCompat();
  refreshStatus();
  refreshLogs();
}

void MainWindow::onSaveTitleProfile() {
  auto* item = titleList_->currentItem();
  if (item == nullptr) {
    model_.append_log(sb::gui::Level::Warn,
                      "profile: no title selected in the Library tab");
    refreshLogs();
    return;
  }
  const std::string root = item->data(Qt::UserRole).toString().toStdString();
  if (model_.set_title_profile(root, model_.graphics(), model_.display())) {
    model_.append_log(sb::gui::Level::Info,
                      "profile saved for " + root + " (graphics + display)");
  } else {
    model_.append_log(sb::gui::Level::Warn,
                      "profile: unknown title root " + root);
  }
  refreshGraphics();
  refreshLogs();
}

void MainWindow::onClearTitleProfile() {
  auto* item = titleList_->currentItem();
  if (item == nullptr) {
    model_.append_log(sb::gui::Level::Warn,
                      "profile: no title selected in the Library tab");
    refreshLogs();
    return;
  }
  const std::string root = item->data(Qt::UserRole).toString().toStdString();
  model_.clear_title_profile(root);
  model_.append_log(sb::gui::Level::Info,
                    "profile cleared for " + root + " (back to globals)");
  refreshGraphics();
  refreshLogs();
}

void MainWindow::onApplyMemory() {
  sb::gui::MemoryView m;
  m.committed_bytes =
      static_cast<std::uint64_t>(committedSpin_->value()) << 20;
  m.total_bytes = static_cast<std::uint64_t>(totalSpin_->value()) << 20;
  m.windows =
      static_cast<unsigned>(windowsBox_->currentText().toUInt());
  m.heap_windows = heapCheck_->isChecked();
  m.budget_bytes = static_cast<std::uint64_t>(budgetSpin_->value()) << 20;
  m.usage_bytes = static_cast<std::uint64_t>(usageSpin_->value()) << 20;
  // Pressure derives from the sampler reading (sb_budget thresholds), not
  // picked by hand. The AdapterFeed seam is what the D3D12 backend will
  // fill from IBudgetSampler::poll (local/non-local VideoMemoryInfo via
  // sb_dxgi::to_sample); the manual spins below keep the same code path
  // the live sampler will use (UMA checkbox = single pool).
  const sb::gui::BudgetSample sample{m.budget_bytes, m.usage_bytes,
                                      m.committed_bytes};
  const sb::gui::BudgetSample non_local{
      static_cast<std::uint64_t>(nonLocalBudgetSpin_->value()) << 20,
      static_cast<std::uint64_t>(nonLocalUsageSpin_->value()) << 20, 0};
  const bool uma = umaCheck_->isChecked();
  const sb::gui::AdapterFeed feed{uma, sample, non_local, !uma};
  m = sb::gui::memory_from_feed(m, feed);
  model_.append_log(sb::gui::Level::Info,
                    std::string("feed: ") + sb::gui::feed_summary(feed));
  bool base_ok = false;
  const std::uint64_t base =
      umaBaseEdit_->text().trimmed().toULongLong(&base_ok, 0);
  m.uma_base = base_ok ? base : 0;
  if (!base_ok) {
    model_.append_log(sb::gui::Level::Warn,
                      "memory: UMA base did not parse; using 0");
  }
  model_.set_memory(m);
  model_.append_log(sb::gui::Level::Info,
                    "memory: " + sb::gui::memory_summary(m));
  refreshMemory();
  refreshLogs();
}

void MainWindow::onShaderScan(int count) {
  auto* item = titleList_->currentItem();
  const std::string root =
      item != nullptr
          ? item->data(Qt::UserRole).toString().toStdString()
          : std::string("synthetic");
  model_.start_shader_job(root, static_cast<std::uint64_t>(count));
  static const char* kStages[] = {"VS", "PS", "GS", "CS", "MS"};
  for (int i = 0; i < count; ++i) {
    // Queued unlabeled on purpose: Prepare labels rows in measured chunks
    // (demo_key16), so the progress bar below reports real work.
    char id[32];
    std::snprintf(id, sizeof(id), "sh%04d", i);
    sb::gui::ShaderRow r;
    r.id = id;
    r.stage = kStages[i % 5];
    r.status = "queued";
    r.ms = 0;
    model_.push_shader_row(root, r);
  }
  model_.append_log(sb::gui::Level::Info,
                    "shaders queued: " + std::to_string(count) + " for " +
                        root);
  refreshShaders();
  refreshLogs();
}

void MainWindow::onShaderImport() {
  auto* item = titleList_->currentItem();
  if (item == nullptr) {
    QMessageBox::information(this, "Shaders",
                             "Select a title in the Library tab first.");
    return;
  }
  const std::string root =
      item->data(Qt::UserRole).toString().toStdString();
  const QDir dir(item->data(Qt::UserRole).toString());
  // Small shader-ish files only (read-only, capped): real containers get
  // classified, everything else lands as unknown-kind rows.
  // Manual import reuses the same portable rule the scan worker applies
  // (suffix + size cap), for titles scanned before the auto-import slice.
  QStringList candidates;
  QDirIterator it(dir.absolutePath(), QDir::Files,
                  QDirIterator::Subdirectories);
  while (it.hasNext() && candidates.size() < 256) {
    it.next();
    if (it.fileInfo().isSymLink()) continue;
    const std::uint64_t size = static_cast<std::uint64_t>(
        it.fileInfo().size() < 0 ? 0 : it.fileInfo().size());
    const QString rel = dir.relativeFilePath(it.filePath());
    if (sb::gui::is_shader_candidate_name(rel.toStdString(), size))
      candidates.push_back(it.filePath());
  }
  if (candidates.empty()) {
    QMessageBox::information(this, "Shaders",
                             "No shader files (.cso/.dxil/.dxbc/.bin/.sbcs, "
                             "≤16 MiB) found under this title.");
    return;
  }
  model_.start_shader_job(root,
                          static_cast<std::uint64_t>(candidates.size()));
  std::uint64_t ok_rows = 0;
  for (const auto& path : candidates) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) continue;
    const QByteArray raw = f.read(16 << 20);
    f.close();
    const QString id = QString::fromStdString(
        sb::gui::shader_id_from_relative(
            dir.relativeFilePath(path).toStdString()));
    if (model_.queue_blob_row(
            root, id.toStdString(),
            reinterpret_cast<const std::uint8_t*>(raw.constData()),
            static_cast<std::size_t>(raw.size()), "?"))
      ++ok_rows;
  }
  model_.append_log(sb::gui::Level::Info,
                    "shaders imported: " + std::to_string(ok_rows) + " of " +
                        std::to_string(candidates.size()) + " file(s) for " +
                        root);
  refreshShaders();
  refreshLogs();
  refreshStatus();
}

void MainWindow::onShaderPrepare() {
  if (prepareActive_) prepareTimer_->stop();  // supersede any running prepare
  auto* item = titleList_->currentItem();
  const std::string root =
      item != nullptr
          ? item->data(Qt::UserRole).toString().toStdString()
          : std::string("synthetic");
  std::string job_root = root;
  auto job = model_.shader_job_for(root);
  if (!job.has_value()) {
    // Fall back to the synthetic job when no title is selected.
    job = model_.shader_job_for("synthetic");
    if (!job.has_value()) return;
    job_root = "synthetic";
  }
  if (job->done) {
    model_.append_log(sb::gui::Level::Info,
                      "prepare: " + job_root + " already done");
    refreshShaders();
    refreshLogs();
    return;
  }
  if (job->cancelled) {
    model_.append_log(sb::gui::Level::Warn,
                      "prepare refused: " + job_root + " cancelled");
    refreshLogs();
    return;
  }
  if (job->paused) model_.resume_shader_job(job_root);
  prepareRoot_ = job_root;
  prepareActive_ = true;
  prepareTimer_->start();
  preparePauseBtn_->setEnabled(true);
  preparePauseBtn_->setText("Pause prepare");
  model_.append_log(sb::gui::Level::Info,
                    "prepare started: " + job_root +
                        " (8 rows/30 ms tick, measured)");
  refreshShaders();
  refreshLogs();
}

void MainWindow::onPrepareTick() {
  if (!prepareActive_) return;
  auto st = model_.prepare_shader_job_step(prepareRoot_, 8);
  if (!st.has_value()) {
    // Paused (timer should already be stopped), cancelled, or finished
    // between ticks: stop and report honestly.
    prepareTimer_->stop();
    prepareActive_ = false;
    preparePauseBtn_->setEnabled(false);
    preparePauseBtn_->setText("Pause prepare");
    auto job = model_.shader_job_for(prepareRoot_);
    if (job.has_value() && job->done && !job->cancelled) {
      std::uint64_t labeled = 0;
      for (const auto& r : job->rows) {
        if (!r.key.empty()) ++labeled;
      }
      model_.append_log(sb::gui::Level::Info,
                        "shaders prepared: " + prepareRoot_ + " (" +
                            std::to_string(labeled) +
                            " demo key(s), non-crypto)");
    } else {
      model_.append_log(sb::gui::Level::Warn,
                        "prepare stopped: " + prepareRoot_);
    }
    refreshShaders();
    refreshLogs();
    return;
  }
  if (st->finished) {
    prepareTimer_->stop();
    prepareActive_ = false;
    preparePauseBtn_->setEnabled(false);
    preparePauseBtn_->setText("Pause prepare");
    model_.append_log(sb::gui::Level::Info,
                      "shaders prepared: " + prepareRoot_ + " (" +
                          std::to_string(st->labeled) +
                          " demo key(s) last tick, non-crypto)");
    refreshShaders();
    refreshLogs();
    return;
  }
  refreshShaders();
}

void MainWindow::onPausePrepare() {
  if (!prepareActive_) return;
  auto job = model_.shader_job_for(prepareRoot_);
  if (!job.has_value()) {
    prepareTimer_->stop();
    prepareActive_ = false;
    preparePauseBtn_->setEnabled(false);
    return;
  }
  if (!job->paused) {
    if (!model_.pause_shader_job(prepareRoot_)) return;
    prepareTimer_->stop();
    preparePauseBtn_->setText("Resume prepare");
    model_.append_log(sb::gui::Level::Info,
                      "prepare paused: " + prepareRoot_);
  } else {
    if (!model_.resume_shader_job(prepareRoot_)) return;
    prepareTimer_->start();
    preparePauseBtn_->setText("Pause prepare");
    model_.append_log(sb::gui::Level::Info,
                      "prepare resumed: " + prepareRoot_);
  }
  refreshShaders();
  refreshLogs();
}

void MainWindow::onShaderCancel() {
  prepareTimer_->stop();
  prepareActive_ = false;
  if (preparePauseBtn_ != nullptr) {
    preparePauseBtn_->setEnabled(false);
    preparePauseBtn_->setText("Pause prepare");
  }
  auto* item = titleList_->currentItem();
  const std::string root =
      item != nullptr
          ? item->data(Qt::UserRole).toString().toStdString()
          : std::string("synthetic");
  if (!model_.cancel_shader_job(root))
    model_.cancel_shader_job("synthetic");
  refreshShaders();
}

void MainWindow::onApplyCompat() {
  const std::string frame = frameEdit_->text().toStdString();
  const std::string dstorage = dstorageEdit_->text().toStdString();
  model_.set_frame_line(frame);
  model_.set_dstorage_line(dstorage);
  const auto issues = sb::gui::validate_compat_lines(frame, dstorage);
  if (issues.empty()) {
    model_.append_log(sb::gui::Level::Info,
                      "compat: " + model_.compat_summary());
  } else {
    std::string msg = "compat issues:";
    for (const auto& e : issues) msg += " [" + e + "]";
    model_.append_log(sb::gui::Level::Warn, msg);
  }
  refreshCompat();
  refreshLogs();
}

void MainWindow::onApplySettings() {
  model_.set_data_root(dataRootEdit_->text().toStdString());
  model_.set_present(presentBox_->currentText().toStdString());
  model_.set_frame_cap_us(
      static_cast<std::uint32_t>(frameCapSpin_->value()));
  model_.set_session_status("settings applied");
  const auto serrs = sb::gui::validate_settings(model_.settings());
  if (serrs.empty()) {
    model_.append_log(sb::gui::Level::Info, "settings applied");
  } else {
    std::string msg = "settings issues:";
    for (const auto& e : serrs) msg += " [" + e + "]";
    model_.append_log(sb::gui::Level::Warn, msg);
  }
  refreshHome();
  refreshStatus();
  refreshLogs();
}

void MainWindow::onExportDiag() {
  diagView_->setPlainText(
      QString::fromStdString(model_.export_diag()));
}

void MainWindow::onSaveConfig() {
  const QString path = QFileDialog::getSaveFileName(
      this, "Save SeriesBridge config", "seriesbridge.sbconfig",
      "SeriesBridge config (*.sbconfig)");
  if (path.isEmpty()) return;
  QFile f(path);
  if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    model_.append_log(sb::gui::Level::Error,
                      "config save failed: cannot open " +
                          path.toStdString());
    refreshLogs();
    return;
  }
  const std::string text = model_.export_config_text();
  const qint64 wrote = f.write(QByteArray::fromStdString(text));
  if (wrote != static_cast<qint64>(text.size())) {
    model_.append_log(sb::gui::Level::Error,
                      "config save failed: short write to " +
                          path.toStdString());
  } else {
    model_.append_log(sb::gui::Level::Info,
                      "config saved to " + path.toStdString() + " (" +
                          std::to_string(text.size()) + " bytes)");
  }
  refreshLogs();
  refreshStatus();
}

void MainWindow::onLoadConfig() {
  const QString path = QFileDialog::getOpenFileName(
      this, "Load SeriesBridge config", "",
      "SeriesBridge config (*.sbconfig)");
  if (path.isEmpty()) return;
  QFile f(path);
  if (!f.open(QIODevice::ReadOnly)) {
    model_.append_log(sb::gui::Level::Error,
                      "config load failed: cannot open " +
                          path.toStdString());
    refreshLogs();
    return;
  }
  const QByteArray raw = f.readAll();
  if (raw.size() > 1024 * 1024) {
    model_.append_log(sb::gui::Level::Error,
                      "config load failed: file over 1 MiB, refusing " +
                          path.toStdString());
    refreshLogs();
    return;
  }
  auto res = model_.import_config_text(raw.toStdString());
  if (!res.ok()) {
    model_.append_log(sb::gui::Level::Error,
                      "config load failed: " + res.status().message());
    refreshLogs();
    return;
  }
  const auto& imp = res.value();
  std::string msg = "config loaded from " + path.toStdString() + " (" +
                    std::to_string(imp.profiles_applied) + " profiles";
  if (imp.profiles_skipped != 0) {
    msg += ", " + std::to_string(imp.profiles_skipped) + " skipped";
  }
  msg += ")";
  model_.append_log(sb::gui::Level::Info, msg);
  for (const auto& w : imp.warnings) {
    model_.append_log(sb::gui::Level::Warn, "config: " + w);
  }
  model_.set_session_status("config loaded");
  refreshHome();
  refreshGraphics();
  refreshLogs();
  refreshStatus();
}

void MainWindow::onLogFilterChanged() { refreshLogs(); }

void MainWindow::onDocSelected() {
  auto* item = docList_->currentItem();
  if (item == nullptr) return;
  auto body = sb::gui::doc_body(
      item->data(Qt::UserRole).toString().toStdString());
  docView_->setPlainText(body.has_value() ? QString::fromStdString(*body)
                                          : QString());
}

// ---- Refreshers (model -> widgets) ----

void MainWindow::refreshHome() {
  const auto serrs = sb::gui::validate_settings(model_.settings());
  if (serrs.empty()) {
    settingsIssues_->setText("Settings: valid.");
  } else {
    std::string s = "Settings issues:";
    for (const auto& e : serrs) s += " [" + e + "]";
    settingsIssues_->setText(QString::fromStdString(s));
  }
  homeStatus_->setText(QString("Status: %1")
                           .arg(QString::fromStdString(
                               model_.session_status())));
  dataRootEdit_->setText(
      QString::fromStdString(model_.settings().data_root));
  presentBox_->setCurrentText(
      QString::fromStdString(model_.settings().present));
  frameCapSpin_->setValue(
      static_cast<int>(model_.settings().frame_cap_us));
}

void MainWindow::refreshLibrary() {
  titleList_->clear();
  for (const auto& t : model_.titles()) {
    QString label = QString::fromStdString(sb::gui::title_label(t));
    auto* item = new QListWidgetItem(label);
    item->setData(Qt::UserRole, QString::fromStdString(t.root));
    titleList_->addItem(item);
  }
}

void MainWindow::refreshGraphics() {
  const auto& c = model_.graphics();
  renderW_->setValue(static_cast<int>(c.render_w));
  renderH_->setValue(static_cast<int>(c.render_h));
  outputW_->setValue(static_cast<int>(c.output_w));
  outputH_->setValue(static_cast<int>(c.output_h));
  int idx = 2;
  switch (c.preset) {
    case sb::gui::FsrPreset::Off: idx = 0; break;
    case sb::gui::FsrPreset::UltraQuality: idx = 1; break;
    case sb::gui::FsrPreset::Quality: idx = 2; break;
    case sb::gui::FsrPreset::Balanced: idx = 3; break;
    case sb::gui::FsrPreset::Performance: idx = 4; break;
  }
  presetBox_->setCurrentIndex(idx);
  gfxSummary_->setText(
      QString::fromStdString(sb::gui::graphics_summary(c)));
  auto errs = sb::gui::validate_graphics(c);
  if (errs.empty()) {
    gfxIssues_->setText("Valid.");
  } else {
    std::string s = "Issues:";
    for (const auto& e : errs) s += " [" + e + "]";
    gfxIssues_->setText(QString::fromStdString(s));
  }
  // Display section: model -> widgets + requested-vs-effective line.
  const auto& d = model_.display();
  windowModeBox_->setCurrentIndex(d.mode == sb::gui::WindowMode::Windowed
                                      ? 0
                                      : (d.mode == sb::gui::WindowMode::Exclusive
                                             ? 2
                                             : 1));
  windowW_->setValue(static_cast<int>(d.window_w));
  windowH_->setValue(static_cast<int>(d.window_h));
  aspectBox_->setCurrentIndex(d.aspect == sb::gui::AspectPolicy::Preserve
                                  ? 0
                                  : (d.aspect == sb::gui::AspectPolicy::Stretch
                                         ? 1
                                         : 2));
  upscalerBox_->setCurrentIndex(d.upscaler == sb::gui::Upscaler::Auto
                                    ? 0
                                    : (d.upscaler == sb::gui::Upscaler::Off
                                           ? 1
                                           : 2));
  vsyncCheck_->setChecked(d.vsync);
  refreshNumSpin_->setValue(static_cast<int>(d.refresh_num));
  refreshDenSpin_->setValue(static_cast<int>(d.refresh_den));
  revertSpin_->setValue(static_cast<int>(d.revert_seconds));
  fallbackEdit_->setText(QString::fromStdString(d.fallback));
  uiScaleSpin_->setValue(d.ui_scale);
  dynamicCheck_->setChecked(d.dynamic_res);
  const auto derrs = sb::gui::validate_display(d);
  if (derrs.empty()) {
    displayIssues_->setText("Display: valid.");
  } else {
    std::string s = "Display issues:";
    for (const auto& e : derrs) s += " [" + e + "]";
    displayIssues_->setText(QString::fromStdString(s));
  }
  const auto dnotes = sb::gui::display_notes(d);
  if (dnotes.empty()) {
    displayNotes_->setText("");
  } else {
    std::string s = "Notes:";
    for (const auto& n : dnotes) s += " [" + n + "]";
    displayNotes_->setText(QString::fromStdString(s));
  }
  // Native mode is assumed until the backend enumerates monitors.
  effectiveLine_->setText(QString::fromStdString(
      "Effective (native assumed 1920x1080): " +
      sb::gui::effective_display_line(c, d, 1920, 1080)));
  auto* sel = titleList_->currentItem();
  if (sel == nullptr) {
    profileLabel_->setText("Profiles: select a title to save its override.");
  } else {
    const std::string root =
        sel->data(Qt::UserRole).toString().toStdString();
    if (model_.profile_for(root).has_value()) {
      profileLabel_->setText(
          QString::fromStdString("Effective for " + root +
                                 ": TITLE PROFILE — " +
                                 sb::gui::effective_display_line(
                                     model_.effective_graphics_for(root),
                                     model_.effective_display_for(root), 1920,
                                     1080)));
    } else {
      profileLabel_->setText(
          QString::fromStdString("Effective for " + root + ": globals."));
    }
  }
}

void MainWindow::refreshMemory() {
  const auto& m = model_.memory();
  committedSpin_->setValue(
      static_cast<int>(m.committed_bytes >> 20));
  totalSpin_->setValue(static_cast<int>(m.total_bytes == 0
                                            ? 16384
                                            : (m.total_bytes >> 20)));
  windowsBox_->setCurrentText(QString::number(m.windows));
  heapCheck_->setChecked(m.heap_windows);
  budgetSpin_->setValue(static_cast<int>(m.budget_bytes >> 20));
  usageSpin_->setValue(static_cast<int>(m.usage_bytes >> 20));
  pressureValue_->setText(QString("pressure: %1 (derived)")
                              .arg(QString::fromStdString(m.pressure)));
  {
    const sb::gui::BudgetSample local{m.budget_bytes, m.usage_bytes, 0};
    const sb::gui::BudgetSample non_local{
        static_cast<std::uint64_t>(nonLocalBudgetSpin_->value()) << 20,
        static_cast<std::uint64_t>(nonLocalUsageSpin_->value()) << 20, 0};
    const bool uma = umaCheck_ == nullptr || umaCheck_->isChecked();
    const sb::gui::AdapterFeed feed{uma, local, non_local, !uma};
    feedSummary_->setText(QString::fromStdString(sb::gui::feed_summary(feed)));
  }
  umaBaseEdit_->setText(
      QString("0x%1").arg(static_cast<qulonglong>(m.uma_base), 0, 16));
  const auto uma_errs = sb::gui::validate_uma_layout(
      m.windows, m.heap_windows, m.uma_base, m.total_bytes);
  if (uma_errs.empty()) {
    umaIssues_->setText("UMA layout: valid.");
  } else {
    std::string s = "UMA layout:";
    for (const auto& e : uma_errs) s += " [" + e + "]";
    umaIssues_->setText(QString::fromStdString(s));
  }
  memSummary_->setText(
      QString::fromStdString(sb::gui::memory_summary(m)));
  auto errs = sb::gui::validate_memory(m);
  if (errs.empty()) {
    memIssues_->setText("Valid.");
  } else {
    std::string s = "Issues:";
    for (const auto& e : errs) s += " [" + e + "]";
    memIssues_->setText(QString::fromStdString(s));
  }
}

void MainWindow::refreshShaders() {
  auto* item = titleList_->currentItem();
  std::string root =
      item != nullptr
          ? item->data(Qt::UserRole).toString().toStdString()
          : std::string("synthetic");
  auto job = model_.shader_job_for(root);
  if (!job.has_value()) job = model_.shader_job_for("synthetic");
  shaderTable_->setRowCount(0);
  if (!job.has_value()) {
    shaderBar_->setRange(0, 1);
    shaderBar_->setValue(0);
    shaderLabel_->setText("No shader job.");
    shaderSummary_->setText("");
    return;
  }
  shaderTable_->setRowCount(static_cast<int>(job->rows.size()));
  for (int r = 0; r < static_cast<int>(job->rows.size()); ++r) {
    const auto& row = job->rows[static_cast<std::size_t>(r)];
    shaderTable_->setItem(r, 0,
                          new QTableWidgetItem(
                              QString::fromStdString(row.id)));
    shaderTable_->setItem(r, 1,
                          new QTableWidgetItem(
                              QString::fromStdString(row.stage)));
    shaderTable_->setItem(r, 2,
                          new QTableWidgetItem(
                              QString::fromStdString(row.status)));
    shaderTable_->setItem(r, 3,
                          new QTableWidgetItem(
                              QString::fromStdString(row.key)));
    shaderTable_->setItem(
        r, 4,
        new QTableWidgetItem(QString::number(static_cast<qulonglong>(
            row.ms))));
    shaderTable_->setItem(r, 5,
                          new QTableWidgetItem(
                              QString::fromStdString(row.kind)));
    shaderTable_->setItem(
        r, 6,
        new QTableWidgetItem(QString::number(static_cast<qulonglong>(
            row.bytes))));
  }
  shaderBar_->setRange(
      0, static_cast<int>(job->total == 0 ? 1 : job->total));
  shaderBar_->setValue(
      static_cast<int>(job->processed > job->total ? job->total
                                                   : job->processed));
  QString st = QString("%1 rows, %2/%3")
                   .arg(static_cast<qulonglong>(job->rows.size()))
                   .arg(static_cast<qulonglong>(job->processed))
                   .arg(static_cast<qulonglong>(job->total));
  if (job->done) st += job->cancelled ? " (cancelled)" : " (done)";
  if (prepareActive_ && root == prepareRoot_) {
    // Chunked prepare in flight: bar + label report measured
    // labeled/total progress, never an estimate.
    if (const auto f = sb::gui::shader_prepare_fraction(job.value())) {
      const int pct = static_cast<int>(*f * 1000.0);
      shaderBar_->setRange(0, 1000);
      shaderBar_->setValue(pct < 0 ? 0 : (pct > 1000 ? 1000 : pct));
      std::uint64_t labeled = 0;
      for (const auto& r : job->rows) {
        if (!r.key.empty()) ++labeled;
      }
      st += QString(" — preparing %1/%2 (%3%)")
                .arg(static_cast<qulonglong>(labeled))
                .arg(static_cast<qulonglong>(
                    job->total > job->rows.size() ? job->total
                                                  : job->rows.size()))
                .arg(static_cast<int>(*f * 100.0));
      if (job->paused) st += " (paused)";
    }
  }
  shaderLabel_->setText(st);
  shaderSummary_->setText(
      QString::fromStdString(sb::gui::shader_job_summary(job.value())));
}

void MainWindow::refreshCompat() {
  const auto& hits = model_.stub_hits();
  stubTable_->setRowCount(static_cast<int>(hits.size()));
  for (int r = 0; r < static_cast<int>(hits.size()); ++r) {
    const auto& h = hits[static_cast<std::size_t>(r)];
    stubTable_->setItem(r, 0,
                        new QTableWidgetItem(
                            QString::fromStdString(h.module)));
    stubTable_->setItem(r, 1,
                        new QTableWidgetItem(
                            QString::fromStdString(h.function)));
    stubTable_->setItem(r, 2,
                        new QTableWidgetItem(
                            QString::fromStdString(h.action)));
    stubTable_->setItem(
        r, 3,
        new QTableWidgetItem(QString::number(
            static_cast<qulonglong>(h.hits))));
  }
  if (frameEdit_->text().isEmpty())
    frameEdit_->setText(
        QString::fromStdString(model_.frame_line()));
  if (dstorageEdit_->text().isEmpty())
    dstorageEdit_->setText(
        QString::fromStdString(model_.dstorage_line()));
  compatSummary_->setText(
      QString::fromStdString(model_.compat_summary()));
  {
    const auto issues = sb::gui::validate_compat_lines(model_.frame_line(),
                                                       model_.dstorage_line());
    if (issues.empty()) {
      compatIssues_->setText("Compat lines: valid.");
    } else {
      std::string s = "Compat issues:";
      for (const auto& e : issues) s += " [" + e + "]";
      compatIssues_->setText(QString::fromStdString(s));
    }
  }
}

void MainWindow::refreshLogs() {
  QString text;
  for (const auto& e : model_.filtered_logs(current_filter(
           infoCheck_, warnCheck_, errorCheck_, logSearch_))) {
    text += QString("[%1] %2\n")
                .arg(level_tag(e.level),
                     QString::fromStdString(e.text));
  }
  logView_->setPlainText(text);
}

void MainWindow::refreshDocs() {
  docList_->clear();
  for (const auto& d : sb::gui::all_docs()) {
    auto* item =
        new QListWidgetItem(QString::fromStdString(d.title));
    item->setData(Qt::UserRole, QString::fromStdString(d.slug));
    docList_->addItem(item);
  }
  if (docList_->count() > 0) docList_->setCurrentRow(0);
  onDocSelected();
}

void MainWindow::refreshStatus() {
  const std::string full = model_.export_diag();
  statusLabel_->setText(QString::fromStdString(
      full.substr(0, full.find('\n'))));
}
