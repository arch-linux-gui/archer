#include "ThemePage.h"
#include "AppPalette.h"
#include "PageChrome.h"

#include <spdlog/spdlog.h>

#include <QApplication>
#include <QButtonGroup>
#include <QFile>
#include <QFutureWatcher>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QStyleHints>
#include <QToolButton>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

namespace
{

// Card preview sizes: the drawn swatch, and the larger one used when screenshots are available
// (16:10, like the screenshots; two cards still fit side by side in the 520 px window).
constexpr QSize SWATCH_SIZE( 130, 90 );
constexpr QSize SCREENSHOT_SIZE( 200, 125 );
constexpr qreal CORNER_RADIUS = 8;

struct ApplyOutcome
{
    Themes::ApplyResult result;
    Themes::CurrentTheme current;
};

QString
displayNameForDesktopEnv( const QString& desktopEnv )
{
    if ( desktopEnv == "kde" )
    {
        return "KDE Plasma";
    }
    if ( desktopEnv == "gnome" )
    {
        return "GNOME";
    }
    if ( desktopEnv == "xfce" )
    {
        return "Xfce";
    }
    return desktopEnv;
}

bool
hasPreview( const Themes::ThemePreset& preset )
{
    return !preset.preview.isEmpty() && QFile::exists( preset.preview );
}

// Small stand-in preview: two overlapping rounded "window" swatches on a background tinted to
// roughly match the preset's light/dark variant - just enough to tell cards apart at a glance.
// Represents the preset's own look, not Archer's own theme, so this never varies with it.
QPixmap
buildSwatchPixmap( bool dark, const QSize& size )
{
    QPixmap pixmap( size );
    pixmap.fill( Qt::transparent );

    QPainter painter( &pixmap );
    painter.setRenderHint( QPainter::Antialiasing );
    // Laid out on the original 130x90 grid, scaled to the requested size.
    painter.scale( size.width() / 130.0, size.height() / 90.0 );

    QPainterPath background;
    background.addRoundedRect( QRectF( 0, 0, 130, 90 ), CORNER_RADIUS, CORNER_RADIUS );
    painter.fillPath( background, QColor( dark ? "#1c1e22" : "#eef0f4" ) );

    QPainterPath rectA;
    rectA.addRoundedRect( QRectF( 14, 16, 70, 44 ), 6, 6 );
    painter.fillPath( rectA, QColor( dark ? "#2f3237" : "#ffffff" ) );

    QPainterPath rectB;
    rectB.addRoundedRect( QRectF( 52, 34, 50, 32 ), 6, 6 );
    painter.fillPath( rectB, QColor( dark ? "#3a3d42" : "#f4f5f7" ) );

    return pixmap;
}

// The preset's screenshot, scaled to fit `size` with its aspect ratio kept, centered, with
// rounded corners like the swatch. Rendered at the screen's pixel density so it stays sharp on
// HiDPI displays.
QPixmap
buildScreenshotPixmap( const QString& path, const QSize& size )
{
    const QPixmap source( path );
    if ( source.isNull() )
    {
        return QPixmap();
    }
    const qreal ratio = qApp->devicePixelRatio();
    auto scaled = source.scaled( size * ratio, Qt::KeepAspectRatio, Qt::SmoothTransformation );
    scaled.setDevicePixelRatio( ratio );
    const QSizeF scaledSize = scaled.deviceIndependentSize();

    QPixmap pixmap( size * ratio );
    pixmap.setDevicePixelRatio( ratio );
    pixmap.fill( Qt::transparent );
    QPainter painter( &pixmap );
    painter.setRenderHint( QPainter::Antialiasing );
    const QRectF target(
        QPointF( ( size.width() - scaledSize.width() ) / 2.0, ( size.height() - scaledSize.height() ) / 2.0 ),
        scaledSize );
    QPainterPath clip;
    clip.addRoundedRect( target, CORNER_RADIUS, CORNER_RADIUS );
    painter.setClipPath( clip );
    painter.drawPixmap( target.topLeft(), scaled );
    return pixmap;
}

}  // namespace

ThemePage::ThemePage( const QString& desktopEnvironment, bool dark, QWidget* parent )
    : QWidget( parent )
    , desktopEnv( desktopEnvironment )
    , themeManager( Themes::getThemeManager( desktopEnvironment ) )
{
    if ( themeManager )
    {
        setupUI( dark );
        rebuildCards();
        refreshCurrentTheme();
    }
    else
    {
        setupUnsupportedUI( dark );
    }
}

bool
ThemePage::initialDarkGuess()
{
    switch ( QGuiApplication::styleHints()->colorScheme() )
    {
    case Qt::ColorScheme::Light:
        return false;
    case Qt::ColorScheme::Dark:
    case Qt::ColorScheme::Unknown:
        break;
    }
    return true;
}

void
ThemePage::setupUI( bool dark )
{
    setObjectName( "themePage" );

    auto* outer = new QVBoxLayout( this );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    const auto header = PageChrome::buildSubHeader( tr( "Set System Theme" ), AppPalette::forSystem( dark ), this );
    subHeader = header.widget;
    connect( header.backButton, &QPushButton::clicked, this, &ThemePage::backRequested );
    outer->addWidget( header.widget );

    auto* content = new QWidget();
    auto* contentLayout = new QVBoxLayout( content );
    contentLayout->setContentsMargins( 24, 20, 24, 20 );
    contentLayout->setSpacing( 18 );

    auto* deRow = new QHBoxLayout();
    deRow->setSpacing( 10 );
    auto* deCaption = new QLabel( tr( "DESKTOP ENVIRONMENT" ) );
    deCaption->setObjectName( "deCaption" );
    auto* deBadge = new QLabel( tr( "Detected: %1" ).arg( displayNameForDesktopEnv( desktopEnv ) ) );
    deBadge->setObjectName( "deBadge" );
    deRow->addWidget( deCaption );
    deRow->addWidget( deBadge );
    deRow->addStretch();
    contentLayout->addLayout( deRow );

    groupsLayout = new QVBoxLayout();
    groupsLayout->setSpacing( 18 );
    contentLayout->addLayout( groupsLayout );
    contentLayout->addStretch();

    outer->addWidget( content, 1 );

    confirmBar = new QWidget();
    confirmBar->setObjectName( "themeConfirmBar" );
    auto* confirmLayout = new QHBoxLayout( confirmBar );
    confirmLayout->setContentsMargins( 18, 12, 18, 12 );

    confirmLabel = new QLabel();
    confirmLabel->setTextFormat( Qt::PlainText );
    confirmLayout->addWidget( confirmLabel, 1 );

    cancelButton = new QPushButton( tr( "Cancel" ) );
    connect( cancelButton, &QPushButton::clicked, this, &ThemePage::hideConfirmBar );
    confirmLayout->addWidget( cancelButton );

    applyButton = new QPushButton( tr( "Apply" ) );
    applyButton->setObjectName( "primaryButton" );
    connect( applyButton, &QPushButton::clicked, this, &ThemePage::onApplyClicked );
    confirmLayout->addWidget( applyButton );

    confirmBar->hide();
    outer->addWidget( confirmBar );

    applyTheme( dark );
}

void
ThemePage::setupUnsupportedUI( bool dark )
{
    auto* outer = new QVBoxLayout( this );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    const auto header = PageChrome::buildSubHeader( tr( "Set System Theme" ), AppPalette::forSystem( dark ), this );
    subHeader = header.widget;
    connect( header.backButton, &QPushButton::clicked, this, &ThemePage::backRequested );
    outer->addWidget( header.widget );

    auto* label = new QLabel( tr( "Theme switching isn't supported on the detected desktop environment (%1)." )
                                  .arg( desktopEnv.isEmpty() ? tr( "unknown" ) : desktopEnv ) );
    label->setWordWrap( true );
    label->setContentsMargins( 24, 20, 24, 20 );
    outer->addWidget( label );
    outer->addStretch();
}

void
ThemePage::applyTheme( bool dark )
{
    const auto& palette = AppPalette::forSystem( dark );

    // The "Detected: X" chip keeps its own fixed colors regardless of theme - it's a
    // self-contained badge, not text set directly against the page background.
    setStyleSheet( QString( "#themePage { background-color: %1; }"
                            "#themePage QLabel { color: %2; }"
                            "#themePage QLabel#deCaption { color: %3; font-size: 11px; font-weight: 700; "
                            "letter-spacing: 1px; }"
                            "#themePage QLabel#deBadge { background-color: #e2ebff; color: #3d6fe0; "
                            "font-size: 11px; font-weight: 600; padding: 3px 10px; border-radius: 9px; }"
                            "#themePage QLabel#familyLabel { color: %2; font-size: 13px; font-weight: 700; }"
                            "#themePage QLabel#themeNote { color: %3; font-style: italic; font-size: 11px; }"
                            "#themePage QToolButton { border: 2px solid transparent; border-radius: 8px; "
                            "padding: 6px; font-size: 12px; font-weight: 600; color: %4; background: "
                            "transparent; }"
                            "#themePage QToolButton:checked { border: 2px solid #3d7eff; color: #3d7eff; }"
                            "#themePage QToolButton:disabled { color: %3; }" )
                       .arg( palette.pageBg, palette.primaryText, palette.mutedText, palette.cardText ) );

    if ( confirmBar )
    {
        confirmBar->setStyleSheet( QString( "#themeConfirmBar { background-color: %1; }"
                                            "#themeConfirmBar QLabel { color: %2; }" )
                                       .arg( palette.chromeBg, palette.chromeText ) );
    }

    if ( subHeader )
    {
        PageChrome::styleSubHeader( subHeader, palette );
    }
}

void
ThemePage::rebuildCards()
{
    pendingPresetId.clear();

    cardGroup = new QButtonGroup( this );
    connect( cardGroup,
             &QButtonGroup::idClicked,
             this,
             [ this ]( int )
             {
                 auto* button = qobject_cast< QToolButton* >( cardGroup->checkedButton() );
                 if ( !button )
                 {
                     return;
                 }
                 selectPreset( button->property( "presetId" ).toString() );
             } );

    const auto presets = themeManager->availablePresets();

    // All cards share one size: the screenshot size if any preset has a screenshot.
    const bool anyScreenshot = std::any_of( presets.cbegin(), presets.cend(), hasPreview );
    const QSize previewSize = anyScreenshot ? SCREENSHOT_SIZE : SWATCH_SIZE;

    QString currentFamily;
    QHBoxLayout* cardsRow = nullptr;
    QVBoxLayout* familySection = nullptr;

    for ( const auto& preset : presets )
    {
        if ( preset.family != currentFamily )
        {
            currentFamily = preset.family;

            familySection = new QVBoxLayout();
            familySection->setSpacing( 10 );

            auto* familyLabel = new QLabel( currentFamily );
            familyLabel->setObjectName( "familyLabel" );
            familySection->addWidget( familyLabel );

            cardsRow = new QHBoxLayout();
            cardsRow->setSpacing( 14 );
            familySection->addLayout( cardsRow );

            if ( preset.id.startsWith( "alg-" ) )
            {
                auto* note = new QLabel( themeManager->algThemeNote() );
                note->setObjectName( "themeNote" );
                familySection->addWidget( note );
            }

            groupsLayout->addLayout( familySection );
        }

        QPixmap preview;
        if ( hasPreview( preset ) )
        {
            preview = buildScreenshotPixmap( preset.preview, previewSize );
        }
        if ( preview.isNull() )
        {
            preview = buildSwatchPixmap( preset.isDark, previewSize );
        }

        auto* card = new QToolButton();
        card->setCheckable( true );
        card->setToolButtonStyle( Qt::ToolButtonTextUnderIcon );
        card->setIconSize( previewSize );
        card->setIcon( preview );
        card->setText( preset.displayName );
        card->setProperty( "presetId", preset.id );
        card->setCursor( Qt::PointingHandCursor );
        card->setFocusPolicy( Qt::NoFocus );

        cardGroup->addButton( card );
        cardsRow->addWidget( card );
    }
    syncCheckedCard();
}

void
ThemePage::selectPreset( const QString& id )
{
    if ( id == appliedPresetId )
    {
        hideConfirmBar();
        return;
    }
    showConfirmBar( id );
}

QString
ThemePage::displayNameFor( const QString& id ) const
{
    for ( const auto& preset : themeManager->availablePresets() )
    {
        if ( preset.id == id )
        {
            return preset.displayName;
        }
    }
    return id;
}

void
ThemePage::showConfirmBar( const QString& id )
{
    pendingPresetId = id;
    confirmLabel->setText( tr( "Apply \"%1\" theme?" ).arg( displayNameFor( id ) ) );
    confirmBar->show();
}

void
ThemePage::hideConfirmBar()
{
    pendingPresetId.clear();
    confirmBar->hide();
    // Undo a tentative click.
    syncCheckedCard();
}

void
ThemePage::syncCheckedCard()
{
    // An exclusive group can't uncheck its last button, which is needed when no preset matches.
    cardGroup->setExclusive( false );
    for ( auto* button : cardGroup->buttons() )
    {
        button->setChecked( button->property( "presetId" ).toString() == appliedPresetId );
    }
    cardGroup->setExclusive( true );
}

void
ThemePage::setBusy( bool isBusy )
{
    busy = isBusy;
    applyButton->setEnabled( !busy );
    cancelButton->setEnabled( !busy );
    for ( auto* button : cardGroup->buttons() )
    {
        button->setEnabled( !busy );
    }
}

void
ThemePage::refreshCurrentTheme()
{
    auto* watcher = new QFutureWatcher< Themes::CurrentTheme >( this );
    connect( watcher,
             &QFutureWatcherBase::finished,
             this,
             [ this, watcher ]()
             {
                 watcher->deleteLater();
                 onCurrentThemeRead( watcher->result() );
             } );
    // The worker gets its own reference to the manager and never touches the page.
    watcher->setFuture( QtConcurrent::run( [ manager = themeManager ]() { return manager->currentTheme(); } ) );
}

void
ThemePage::onCurrentThemeRead( const Themes::CurrentTheme& current )
{
    spdlog::debug( "Current theme preset: '{}' (dark: {}, known: {})",
                   current.presetId.toStdString(),
                   current.dark,
                   current.known );
    if ( !current.known )
    {
        return;
    }

    appliedPresetId = current.presetId;
    if ( pendingPresetId.isEmpty() )
    {
        syncCheckedCard();
    }

    applyTheme( current.dark );
    Q_EMIT systemThemeDetected( current.dark );
}

void
ThemePage::onApplyClicked()
{
    if ( busy || pendingPresetId.isEmpty() )
    {
        return;
    }

    const QString id = pendingPresetId;
    const QString name = displayNameFor( id );
    spdlog::info( "Applying theme preset: {}", id.toStdString() );

    setBusy( true );
    confirmLabel->setText( tr( "Applying \"%1\"..." ).arg( name ) );

    auto* watcher = new QFutureWatcher< ApplyOutcome >( this );
    connect( watcher,
             &QFutureWatcherBase::finished,
             this,
             [ this, watcher, name ]()
             {
                 watcher->deleteLater();
                 const auto outcome = watcher->result();

                 setBusy( false );
                 pendingPresetId.clear();
                 confirmBar->hide();
                 // Re-check the card for what the desktop now really uses and let the rest of
                 // Archer follow its light/dark state.
                 onCurrentThemeRead( outcome.current );

                 if ( outcome.result.ok() )
                 {
                     Q_EMIT toastRequested( tr( "Theme \"%1\" applied" ).arg( name ) );
                 }
                 else
                 {
                     Q_EMIT toastRequested( tr( "Theme \"%1\" only partly applied: setting the %2 failed" )
                                                .arg( name, outcome.result.failedStep ) );
                 }
             } );
    watcher->setFuture( QtConcurrent::run(
        [ manager = themeManager, id ]()
        {
            ApplyOutcome outcome;
            outcome.result = manager->applyPreset( id );
            outcome.current = manager->currentTheme();
            return outcome;
        } ) );
}
