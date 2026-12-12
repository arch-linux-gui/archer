#ifndef HARDWAREPAGE_H
#define HARDWAREPAGE_H

#include "utils/DriverPlan.h"
#include "utils/HardwareInfo.h"

#include <QList>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>

class QCheckBox;
class QLabel;
class QPushButton;
class QVBoxLayout;

template < typename T >
class QFutureWatcher;

// Hardware and Drivers, as an in-window page: what Hardware::detect() found (CPU, GPUs, memory,
// virtual machine) and DriverPlan's description of it: the microcode, each GPU's driver in use and
// installed driver packages, and the packages the user may choose to install. Nothing is
// pre-selected. "Install with Explorer" starts `explorer --install <packages>`: Explorer shows its
// own confirmation and does the installing; archer runs nothing as root here. Detection runs on a
// worker thread (QtConcurrent), never on the GUI thread.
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
        QString explorerPath;  // QStandardPaths::findExecutable( "explorer" ); empty if not installed
    };

    // Starts a program detached; returns whether it started. QProcess::startDetached by default.
    using Launcher = std::function< bool( const QString& program, const QStringList& arguments ) >;

    explicit HardwarePage( bool dark, QWidget* parent = nullptr );

    // Starts the first scan if there hasn't been one.
    void showOverview();

    // Re-colors the page for a possibly-changed system theme.
    void applyTheme( bool dark );

    // Detects again on a worker thread; ignored while a scan runs.
    void rescan();

    // Shows a scan's result. rescan() ends here; tests call it with a hand-built Scan.
    void showScan( const Scan& scan );

    // The options whose boxes are checked (never installed or unavailable ones).
    [[nodiscard]] QList< DriverPlan::Option > checkedOptions() const;

    // Replaces how Explorer is started (tests).
    void setLauncher( Launcher launch );

Q_SIGNALS:
    void backRequested();
    void toastRequested( const QString& message );

private:
    struct Row
    {
        QCheckBox* box = nullptr;
        DriverPlan::Option option;
    };

    QWidget* buildHardwareSection( const Scan& scan );
    QWidget* buildDriversSection( const Scan& scan );
    QWidget* buildGpuStatus( const HardwareInfo::Gpu& gpu, const DriverPlan::GpuStatus& status );
    QWidget* buildOptionRow( const DriverPlan::Option& option );
    void setScanning( bool scanning );
    void refreshButtons();
    void installWithExplorer();
    void openExplorerSettings();
    void copySummary();

    bool dark = true;
    bool scanned = false;
    bool scanning = false;
    Scan current;
    QList< Row > rows;
    Launcher launcher;

    QWidget* header = nullptr;
    QVBoxLayout* resultsLayout = nullptr;
    QWidget* results = nullptr;
    QLabel* busyLabel = nullptr;
    QLabel* statusLabel = nullptr;
    QLabel* copiedLabel = nullptr;
    QPushButton* installButton = nullptr;
    QPushButton* copyButton = nullptr;
    QPushButton* rescanButton = nullptr;

    QFutureWatcher< Scan >* scanWatcher = nullptr;
};

#endif  // HARDWAREPAGE_H
