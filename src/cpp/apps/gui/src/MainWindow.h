#pragma once
// SeriesBridge Qt launcher shell: renders sb::gui::AppModel.
//
// Eight tabs mirror the M1 web shell (Home, Library, Graphics, Memory,
// Shaders, Compat, Logs, Docs). All state lives in the portable AppModel;
// this window only renders + forwards user actions. Game folders stay
// read-only; reports/caches go to the configured data root. The read-only
// folder walk runs on a worker QThread in two passes (count, then size)
// so the progress bar shows real totals; the same pass-2 walk also streams
// shader candidates (sb_gui::shaderFound) and the picked exe's embedded
// "*.dll" names (the latter routed through sb_hle::Router into the Compat
// tab as a module-presence hint, never proof). The walk is cooperatively
// cancellable (Cancel button + title remove request it; the worker polls
// between batches and reports "cancelled"). Shader rows land live via
// the portable queue_blob_row + retotal_shader_job pair (capped reads)
// with a per-kind/cached/bytes header summary; demo keys are FNV-1a64
// labels, never content hashes. "Prepare" runs chunked on a UI timer (8
// rows/tick via prepare_shader_job_step) so the bar shows measured
// labeled/total progress with Pause/Resume; row intake stays open while
// paused. Home offers Save/Load config (versioned sb_gui snapshot text,
// local .sbconfig files only). Memory pressure flows through the
// AdapterFeed seam (UMA/discrete spins; the D3D12 IBudgetSampler will fill
// the same shape via sb_dxgi::to_sample); today it carries the manual
// budget/usage spins.

#include <QMainWindow>
#include <QObject>
#include <QString>
#include <QStringList>
#include <atomic>
#include <cstdint>
#include <string>

#include "sb/gui.h"

class QListWidget;
class QTextEdit;
class QTextBrowser;
class QLabel;
class QTabWidget;
class QProgressBar;
class QTableWidget;
class QComboBox;
class QSpinBox;
class QDoubleSpinBox;
class QPushButton;
class QCheckBox;
class QLineEdit;
class QThread;
class QTimer;

// Read-only title-folder walk. Never writes; never executes guest code.
class ScanWorker : public QObject {
  Q_OBJECT
 public:
  explicit ScanWorker(QString root, QObject* parent = nullptr);

  void requestCancel();  // thread-safe; run() polls it between batches

 public slots:
  void run();

 signals:
  void progress(unsigned long long processed, unsigned long long total);
  // shaderFound carries one title-relative shader-candidate path per
  // emission (portable suffix + size rule, capped at 256 per walk); the
  // slot reads + analyzes it so the Shaders tab fills while pass 2 runs.
  void shaderFound(QString relPath);
  // stubMods entries are "module|Action" (capitalized Hle/System/Stub/
  // Unsupported) from routing the exe's embedded *.dll names.
  void finished(bool ok, QString error, unsigned long long files,
                unsigned long long bytes, QString exe, QString displayName,
                QString identity, QStringList stubMods);

 private:
  QString root_;
  std::atomic<bool> cancel_{false};
};

class MainWindow : public QMainWindow {
  Q_OBJECT
 public:
  explicit MainWindow(QWidget* parent = nullptr);
  ~MainWindow() override;

 private slots:
  void onTabChanged(int index);
  void onAddTitle();
  void onRemoveTitle();
  void onScanSelected();
  void onCancelScan();
  void onScanProgress(unsigned long long processed, unsigned long long);
  void onShaderFound(QString relPath);
  void onScanFinished(bool ok, QString error, unsigned long long files,
                      unsigned long long bytes, QString exe, QString displayName,
                      QString identity, QStringList stubMods);
  void onClearLogs();
  void onApplyGraphics();
  void onApplyDisplay();
  void onResetPanels();
  void onSaveTitleProfile();
  void onClearTitleProfile();
  void onApplyMemory();
  void onShaderScan(int count);
  void onShaderImport();
  void onShaderPrepare();
  void onPrepareTick();   // one chunked prepare step (timer-driven)
  void onPausePrepare();  // pause/resume the chunked prepare run
  void onShaderCancel();
  void onApplyCompat();
  void onApplySettings();
  void onExportDiag();
  void onSaveConfig();  // file dialog + export_config_text (local file only)
  void onLoadConfig();  // file dialog + import_config_text, then refresh
  void onLogFilterChanged();
  void onDocSelected();

 private:
  void buildHomeTab();
  void buildLibraryTab();
  void buildGraphicsTab();
  void buildMemoryTab();
  void buildShadersTab();
  void buildCompatTab();
  void buildLogsTab();
  void buildDocsTab();
  void refreshLibrary();
  void refreshGraphics();
  void refreshMemory();
  void refreshShaders();
  void refreshCompat();
  void refreshLogs();
  void refreshDocs();
  void refreshHome();
  void refreshStatus();
  void stopScanThread();

  sb::gui::AppModel model_;
  QTabWidget* tabs_ = nullptr;
  // Library.
  QListWidget* titleList_ = nullptr;
  QProgressBar* scanBar_ = nullptr;
  QPushButton* scanCancelBtn_ = nullptr;
  QLabel* scanLabel_ = nullptr;
  // Home / settings.
  QLabel* homeStatus_ = nullptr;
  QLineEdit* dataRootEdit_ = nullptr;
  QComboBox* presentBox_ = nullptr;
  QSpinBox* frameCapSpin_ = nullptr;
  QLabel* settingsIssues_ = nullptr;  // validate_settings output
  QTextEdit* diagView_ = nullptr;
  // Graphics.
  QSpinBox* renderW_ = nullptr;
  QSpinBox* renderH_ = nullptr;
  QSpinBox* outputW_ = nullptr;
  QSpinBox* outputH_ = nullptr;
  QComboBox* presetBox_ = nullptr;
  QLabel* gfxSummary_ = nullptr;
  QLabel* gfxIssues_ = nullptr;
  // Display (Resolution doc sections 9/14; output dims shared with the
  // Graphics spins above — one presentation size, two validated views).
  QComboBox* windowModeBox_ = nullptr;
  QSpinBox* windowW_ = nullptr;  // 0 = auto (follow output)
  QSpinBox* windowH_ = nullptr;  // 0 = auto
  QComboBox* aspectBox_ = nullptr;
  QComboBox* upscalerBox_ = nullptr;
  QCheckBox* vsyncCheck_ = nullptr;
  QSpinBox* refreshNumSpin_ = nullptr;  // 0 = auto (needs den 0 too)
  QSpinBox* refreshDenSpin_ = nullptr;
  QSpinBox* revertSpin_ = nullptr;  // seconds, timed-revert window
  QLineEdit* fallbackEdit_ = nullptr;
  QDoubleSpinBox* uiScaleSpin_ = nullptr;
  QCheckBox* dynamicCheck_ = nullptr;  // later milestone: warns honestly
  QLabel* displayIssues_ = nullptr;    // validate_display output
  QLabel* displayNotes_ = nullptr;      // display_notes output
  QLabel* effectiveLine_ = nullptr;     // requested-vs-effective line
  QLabel* profileLabel_ = nullptr;      // title profile vs global source
  // Memory.
  QSpinBox* committedSpin_ = nullptr;  // MiB
  QSpinBox* totalSpin_ = nullptr;      // MiB
  QComboBox* windowsBox_ = nullptr;
  QCheckBox* heapCheck_ = nullptr;
  QCheckBox* umaCheck_ = nullptr;  // checked = UMA single pool
  QSpinBox* budgetSpin_ = nullptr;  // MiB, 0 = unknown
  QSpinBox* usageSpin_ = nullptr;   // MiB
  QSpinBox* nonLocalBudgetSpin_ = nullptr;  // MiB, discrete only
  QSpinBox* nonLocalUsageSpin_ = nullptr;   // MiB, discrete only
  QLabel* feedSummary_ = nullptr;  // AdapterFeed one-liner
  QLabel* pressureValue_ = nullptr;  // derived via sb_gui pressure_for
  QLineEdit* umaBaseEdit_ = nullptr;  // hex UMA base, "0x..." or decimal
  QLabel* umaIssues_ = nullptr;
  QLabel* memSummary_ = nullptr;
  QLabel* memIssues_ = nullptr;
  // Shaders.
  QTableWidget* shaderTable_ = nullptr;
  QProgressBar* shaderBar_ = nullptr;
  QLabel* shaderLabel_ = nullptr;
  QLabel* shaderSummary_ = nullptr;  // per-kind/cached/bytes header
  QPushButton* preparePauseBtn_ = nullptr;
  QTimer* prepareTimer_ = nullptr;  // chunked prepare driver (UI thread)
  std::string prepareRoot_;         // job the timer is preparing
  bool prepareActive_ = false;
  // Compat.
  QTableWidget* stubTable_ = nullptr;
  QLineEdit* frameEdit_ = nullptr;
  QLineEdit* dstorageEdit_ = nullptr;
  QSpinBox* dstorageCapSpin_ = nullptr;  // 0..70000, backend needs >=2
  QSpinBox* dstoragePriSpin_ = nullptr;  // -1..2, memory queues need 2
  QCheckBox* dstorageMemCheck_ = nullptr;  // memory queue
  QLabel* compatSummary_ = nullptr;
  QLabel* compatIssues_ = nullptr;  // validation of the two lines
  // Logs.
  QCheckBox* infoCheck_ = nullptr;
  QCheckBox* warnCheck_ = nullptr;
  QCheckBox* errorCheck_ = nullptr;
  QLineEdit* logSearch_ = nullptr;
  QTextEdit* logView_ = nullptr;
  // Docs.
  QListWidget* docList_ = nullptr;
  QTextBrowser* docView_ = nullptr;
  // Status + scan thread.
  QLabel* statusLabel_ = nullptr;
  QThread* scanThread_ = nullptr;
  ScanWorker* scanWorker_ = nullptr;  // owned by the scan thread chain
  QString scanRoot_;
  bool scanSawTotal_ = false;
};
