#ifndef WELCOMEWINDOW_H
#define WELCOMEWINDOW_H

#include <QMainWindow>
#include <QString>
#include <QTimer>
#include <memory>

#include "utils/ProcessRunner.h"

class QCheckBox;
class QFrame;
class QLabel;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;
class AboutPage;
class HardwarePage;
class MirrorlistPage;
class ThemePage;

namespace Updates
{
class Runner;
}

class WelcomeWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit WelcomeWindow( QWidget* parent = nullptr );
    ~WelcomeWindow() override = default;

protected:
    void resizeEvent( QResizeEvent* event ) override;
    // Closing while pacman or reflector runs would cut their output pipe. Archer warns, and on
    // confirmation hides the window and quits once the operation has finished.
    void closeEvent( QCloseEvent* event ) override;

private:
    // Constants
    static constexpr int WINDOW_WIDTH = 520;
    static constexpr int LOG_VIEW_HEIGHT = 140;
    static constexpr int LOGO_SIZE = 38;
    static constexpr int ICON_SIZE = 18;
    static constexpr int TOAST_DURATION_MS = 1800;

    // Setup methods
    void setupWindow();
    void applyStylesheet();
    void setupUI();
    void setupCalamaresMonitoring();

    // Home page construction
    QWidget* buildHomePage();
    void addHeader( QVBoxLayout* layout );
    void addBasicUtilitiesSection( QVBoxLayout* layout );
    void addProjectInformationSection( QVBoxLayout* layout );
    void addLogSection( QVBoxLayout* layout );

    QPushButton* createButtonWithIcon( const QString& label, const QString& iconName, bool fromFile );

    // Navigation between the single-window pages
    void goHome();
    void goMirrorlist();
    void goHardware();
    void goTheme();
    void goAbout();
    // Makes `page` current and lets it alone decide the stack's size (the other pages get an
    // Ignored size policy, otherwise QStackedWidget would size every page to the tallest one).
    void showPage( QWidget* page );

    // Window height follows the content: the home page (taller while the log is expanded) or the
    // current page, whichever needs more. Not applied once the user has resized the window by
    // hand or maximized it; the layout's minimum size still keeps every page fully visible.
    [[nodiscard]] bool shouldAutoFitHeight() const;
    void fitHeightToContent( bool autoFit );

    // Activity log (Home page) / toast notifications (float over every page)
    void appendActivityLog( const QString& message );
    void showToast( const QString& message );
    void positionToast();
    void toggleLogSection();

    // Re-applies light/dark everywhere: the app-wide stylesheet plus every page that has its own
    // local one. Connected to ThemePage::systemThemeDetected, which fires once the desktop's theme
    // has been read at startup and again after every apply. No-op if `dark` didn't change.
    void applySystemTheme( bool dark );

    // Slots
    void onInstallAlg();
    void onScreenResolution();
    void onUpdateSystem();
    void onLaunchAppStore();
    void onAutostartToggled( bool checked );
    void onWebsite();
    void onGithub();
    void onDiscord();
    void checkCalamaresStatus();
    void onUpdatesLineOutput( const QString& line );
    void onUpdatesFinished( const ProcessRunner::Result& result );
    void quitIfPendingAndIdle();

    // True while any privileged operation runs: a system update, a mirrorlist update or a driver
    // change. Only one may run at a time.
    [[nodiscard]] bool isPrivilegedOperationRunning() const;

    // Starts an Updates::Runner operation (the system upgrade) with the shared
    // "already running" guard, activity log entry, toast, and log-panel auto-expand.
    void startUpdatesOperation( const QString& label, const QStringList& pacmanArgs );

    // Member variables
    QString desktopEnv;
    bool isLiveISO = false;
    bool isDarkTheme = true;

    QStackedWidget* pages = nullptr;
    QWidget* homePage = nullptr;
    // The height fitHeightToContent() last gave the window; any other height above the layout's
    // minimum means the user resized it.
    int autoFittedHeight = -1;
    MirrorlistPage* mirrorlistPage = nullptr;
    HardwarePage* hardwarePage = nullptr;
    ThemePage* themePage = nullptr;
    AboutPage* aboutPage = nullptr;

    QPushButton* installButton = nullptr;
    QPushButton* updateSystemButton = nullptr;
    QCheckBox* autostartSwitch = nullptr;

    QPushButton* logToggleButton = nullptr;
    QPlainTextEdit* logView = nullptr;
    bool logExpanded = false;

    QFrame* headerSeparator = nullptr;
    QFrame* logSeparator = nullptr;

    Updates::Runner* updatesRunner = nullptr;
    QString currentUpdatesOperationLabel;
    bool quitWhenIdle = false;

    QLabel* toastLabel = nullptr;
    QTimer* toastTimer = nullptr;

    std::unique_ptr< QTimer > calamaresTimer;
};

#endif  // WELCOMEWINDOW_H
