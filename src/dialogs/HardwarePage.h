#ifndef HARDWAREPAGE_H
#define HARDWAREPAGE_H

#include "utils/DriverPlan.h"
#include "utils/HardwareInfo.h"
#include "utils/ProcessRunner.h"

#include <QList>
#include <QString>
#include <QWidget>

#include <functional>

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;

template < typename T >
class QFutureWatcher;

namespace Updates
{
class Runner;
}

// Hardware and Drivers, as an in-window page: what Hardware::detect() found (CPU, GPUs and the
// driver each one uses, memory, virtual machine), DriverPlan's recommendations as rows to check,
// and Apply, which runs `pkexec archer-helper install-drivers ...` and shows its output in a log
// sub-view. Detection runs on a worker thread (QtConcurrent), never on the GUI thread.
class HardwarePage : public QWidget
{
    Q_OBJECT

public:
    // One detection run: what the page shows.
    struct Scan
    {
        HardwareInfo::Machine machine;
        HardwareInfo::SystemState state;
        DriverPlan::Plan plan;
    };

    explicit HardwarePage( bool dark, QWidget* parent = nullptr );

    // Shows the overview sub-view, and starts the first scan if there hasn't been one.
    void showOverview();

    // Re-colors the page for a possibly-changed system theme.
    void applyTheme( bool dark );

    // Detects again on a worker thread; ignored while a scan or an apply runs.
    void rescan();

    // Shows a scan's result. rescan() ends here; tests call it with a hand-built Scan.
    void showScan( const Scan& scan );

    // True while pkexec archer-helper install-drivers runs.
    [[nodiscard]] bool isApplying() const;

    // Asked before Apply starts: true if another privileged operation (a system update, a
    // mirrorlist update) runs, in which case Apply only shows a toast.
    void setOtherOperationRunning( std::function< bool() > check );

    // The items whose rows are checked (never satisfied or uninstallable ones).
    [[nodiscard]] QList< DriverPlan::Item > checkedItems() const;

    // The confirmation text for applying changes: what is removed, installed and enabled, and the
    // commands archer-helper runs for it.
    [[nodiscard]] static QString confirmationText( const DriverPlan::Changes& changes );

Q_SIGNALS:
    void backRequested();
    void toastRequested( const QString& message );
    // An apply finished (successfully or not).
    void applyFinished();

private:
    struct Row
    {
        QCheckBox* box = nullptr;
        DriverPlan::Item item;
    };

    QWidget* buildOverview();
    QWidget* buildLogView();
    QWidget* buildHardwareSection( const Scan& scan );
    QWidget* buildDriversSection( const Scan& scan );
    QWidget* buildItemRow( const DriverPlan::Item& item );
    void setScanning( bool scanning );
    void refreshButtons();
    void onApplyClicked();
    void startApply( const QList< DriverPlan::Item >& items );
    void onApplyFinished( const ProcessRunner::Result& result );
    void copySummary();
    void openExplorer();

    bool dark = true;
    bool scanned = false;
    bool scanning = false;
    bool restartPending = false;
    bool appliedNeedsRestart = false;
    Scan current;
    QList< Row > rows;
    std::function< bool() > otherOperationRunning;

    QStackedWidget* stack = nullptr;
    QWidget* overview = nullptr;
    QWidget* logView = nullptr;
    QWidget* overviewHeader = nullptr;
    QWidget* logHeader = nullptr;

    QVBoxLayout* resultsLayout = nullptr;
    QWidget* results = nullptr;
    QLabel* busyLabel = nullptr;
    QLabel* restartBanner = nullptr;
    QLabel* copiedLabel = nullptr;
    QPushButton* applyButton = nullptr;
    QPushButton* copyButton = nullptr;
    QPushButton* rescanButton = nullptr;

    QLabel* logStatus = nullptr;
    QPlainTextEdit* log = nullptr;
    QPushButton* logCloseButton = nullptr;

    QFutureWatcher< Scan >* scanWatcher = nullptr;
    Updates::Runner* runner = nullptr;
};

#endif  // HARDWAREPAGE_H
