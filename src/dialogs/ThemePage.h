#ifndef THEMEPAGE_H
#define THEMEPAGE_H

#include "../utils/Themes.h"

#include <QSize>
#include <QString>
#include <QWidget>
#include <memory>

class QButtonGroup;
class QLabel;
class QPushButton;
class QVBoxLayout;

// "Set System Theme" page: detects the desktop environment, then presents every preset the
// active Themes::ThemeManager reports (grouped by family - "Default" vs. "ALG Theme" - with no
// per-DE naming hardcoded here) as a grid of preview cards. Picking a card doesn't apply
// immediately; a confirm bar appears so the user commits deliberately, since applying runs
// several real system commands rather than a single instant toggle.
//
// Reading the current theme and applying a preset both block on external commands, so they run
// on a QtConcurrent worker; the page stays responsive and Apply is disabled meanwhile.
class ThemePage : public QWidget
{
    Q_OBJECT

public:
    explicit ThemePage( const QString& desktopEnvironment, bool dark, QWidget* parent = nullptr );

    // Re-colors the page for a possibly-changed system theme; layout is untouched.
    void applyTheme( bool dark );

    // Archer's light/dark guess before the theme manager has read the desktop's configuration:
    // Qt's platform hint, or dark (Archer's traditional look) if Qt can't tell. Never blocks.
    static bool initialDarkGuess();

Q_SIGNALS:
    void backRequested();
    void toastRequested( const QString& message );
    // Emitted whenever the page has (re)read the desktop's theme - at startup and after an apply -
    // so the rest of Archer's UI can follow the system's light/dark state.
    void systemThemeDetected( bool dark );

private:
    void setupUI( bool dark );
    void setupUnsupportedUI( bool dark );
    void rebuildCards();
    void selectPreset( const QString& id );
    void showConfirmBar( const QString& id );
    void hideConfirmBar();
    void syncCheckedCard();
    void setBusy( bool busy );
    void refreshCurrentTheme();
    void onCurrentThemeRead( const Themes::CurrentTheme& current );
    void onApplyClicked();
    QString displayNameFor( const QString& id ) const;

    QString desktopEnv;
    // Shared with the worker threads, so a page destroyed mid-apply can't free it under them.
    std::shared_ptr< const Themes::ThemeManager > themeManager;

    QWidget* subHeader = nullptr;
    QVBoxLayout* groupsLayout = nullptr;
    QButtonGroup* cardGroup = nullptr;
    QWidget* confirmBar = nullptr;
    QLabel* confirmLabel = nullptr;
    QPushButton* applyButton = nullptr;
    QPushButton* cancelButton = nullptr;
    QString pendingPresetId;
    QString appliedPresetId;
    bool busy = false;
};

#endif  // THEMEPAGE_H
