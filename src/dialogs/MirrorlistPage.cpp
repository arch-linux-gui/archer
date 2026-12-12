#include "MirrorlistPage.h"
#include "AppPalette.h"
#include "HelperProtocol.h"
#include "MirrorListParsing.h"
#include "PageChrome.h"
#include "utils/Updates.h"

#include <spdlog/spdlog.h>

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTreeWidget>
#include <QVBoxLayout>

MirrorlistPage::MirrorlistPage( bool dark, QWidget* parent )
    : QWidget( parent )
    , runner( new Updates::Runner( this ) )
{
    connect( runner, &Updates::Runner::lineOutput, this, &MirrorlistPage::processLogLine );
    connect( runner, &Updates::Runner::finished, this, &MirrorlistPage::onUpdateFinished );

    setupUI( dark );

    spdlog::debug( "MirrorlistPage initialized" );
}

void
MirrorlistPage::setupUI( bool dark )
{
    auto* outer = new QVBoxLayout( this );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    stack = new QStackedWidget( this );

    configPage = buildConfigPage( dark );
    logPage = buildLogPage( dark );
    stack->addWidget( configPage );
    stack->addWidget( logPage );

    outer->addWidget( stack, 1 );
}

bool
MirrorlistPage::isUpdating() const
{
    return runner->isRunning();
}

void
MirrorlistPage::setOtherOperationRunning( std::function< bool() > check )
{
    otherOperationRunning = std::move( check );
}

void
MirrorlistPage::refreshUpdateButton()
{
    updateButton->setEnabled( !isUpdating() && !selectedCountries.isEmpty() );
}

void
MirrorlistPage::resetToConfig()
{
    stack->setCurrentWidget( configPage );
}

void
MirrorlistPage::applyTheme( bool dark )
{
    const auto& palette = AppPalette::forSystem( dark );
    if ( configSubHeader )
    {
        PageChrome::styleSubHeader( configSubHeader, palette );
    }
    if ( logSubHeader )
    {
        PageChrome::styleSubHeader( logSubHeader, palette );
    }
}

QWidget*
MirrorlistPage::buildConfigPage( bool dark )
{
    auto* page = new QWidget();
    auto* outer = new QVBoxLayout( page );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    const auto header = PageChrome::buildSubHeader( "Update MirrorList", AppPalette::forSystem( dark ), page );
    configSubHeader = header.widget;
    connect( header.backButton, &QPushButton::clicked, this, &MirrorlistPage::backRequested );
    outer->addWidget( header.widget );

    auto* content = new QWidget();
    auto* layout = new QVBoxLayout( content );
    layout->setSpacing( 12 );
    layout->setContentsMargins( 18, 14, 18, 14 );

    setupCountriesSection( layout );
    setupProtocolSection( layout );
    setupSortSection( layout );
    setupSettingsSection( layout );
    layout->addStretch();

    outer->addWidget( content, 1 );

    // Buttons (Update and Close)
    auto* buttonLayout = new QHBoxLayout();
    buttonLayout->setContentsMargins( 18, 12, 18, 12 );
    buttonLayout->setSpacing( 10 );

    updateButton = new QPushButton( "Update" );
    updateButton->setEnabled( false );
    connect( updateButton, &QPushButton::clicked, this, &MirrorlistPage::onUpdateClicked );

    auto* closeButton = new QPushButton( "Close" );
    connect( closeButton, &QPushButton::clicked, this, &MirrorlistPage::backRequested );

    buttonLayout->addWidget( updateButton );
    buttonLayout->addWidget( closeButton );
    outer->addLayout( buttonLayout );

    return page;
}

QWidget*
MirrorlistPage::buildLogPage( bool dark )
{
    auto* page = new QWidget();
    auto* outer = new QVBoxLayout( page );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    const auto header = PageChrome::buildSubHeader( "Update Progress", AppPalette::forSystem( dark ), page );
    logSubHeader = header.widget;
    connect( header.backButton, &QPushButton::clicked, this, &MirrorlistPage::resetToConfig );
    outer->addWidget( header.widget );

    auto* content = new QWidget();
    auto* contentLayout = new QVBoxLayout( content );
    contentLayout->setContentsMargins( 10, 10, 10, 10 );

    logTree = new QTreeWidget();
    logTree->setHeaderLabels( { "Server", "Rate", "Time" } );
    logTree->header()->setSectionResizeMode( 0, QHeaderView::Stretch );
    logTree->setAlternatingRowColors( true );
    contentLayout->addWidget( logTree );

    outer->addWidget( content, 1 );

    auto* buttonLayout = new QHBoxLayout();
    buttonLayout->setContentsMargins( 18, 12, 18, 12 );

    logCloseButton = new QPushButton( "Updating..." );
    logCloseButton->setEnabled( false );
    logCloseButton->setObjectName( "primaryButton" );
    connect( logCloseButton, &QPushButton::clicked, this, &MirrorlistPage::resetToConfig );
    buttonLayout->addWidget( logCloseButton );

    outer->addLayout( buttonLayout );

    return page;
}

void
MirrorlistPage::setupCountriesSection( QVBoxLayout* layout )
{
    auto* group = new QGroupBox( "Countries" );
    auto* grid = new QGridLayout();
    grid->setSpacing( 10 );

    const QStringList countries
        = { "Australia", "Brazil",      "Canada", "China",  "France",         "Germany",      "India",
            "Japan",     "Netherlands", "Russia", "Sweden", "United Kingdom", "United States" };

    for ( int i = 0; i < countries.size(); ++i )
    {
        const auto& country = countries[ i ];
        auto* checkbox = new QCheckBox( country );
        checkbox->setFocusPolicy( Qt::NoFocus );
        connect( checkbox, &QCheckBox::toggled, this, &MirrorlistPage::onCountryToggled );
        countryCheckboxes[ country ] = checkbox;
        grid->addWidget( checkbox, i / 2, i % 2 );
    }

    group->setLayout( grid );
    layout->addWidget( group );
}

void
MirrorlistPage::setupProtocolSection( QVBoxLayout* layout )
{
    auto* group = new QGroupBox( "Protocols" );
    auto* hbox = new QHBoxLayout();

    httpsCheck = new QCheckBox( "HTTPS" );
    httpsCheck->setChecked( true );
    httpsCheck->setFocusPolicy( Qt::NoFocus );

    httpCheck = new QCheckBox( "HTTP" );
    httpCheck->setFocusPolicy( Qt::NoFocus );

    hbox->addWidget( httpsCheck );
    hbox->addWidget( httpCheck );
    hbox->addStretch();

    group->setLayout( hbox );
    layout->addWidget( group );
}

void
MirrorlistPage::setupSortSection( QVBoxLayout* layout )
{
    auto* group = new QGroupBox( "Sort By" );
    auto* hbox = new QHBoxLayout();

    sortCombo = new QComboBox();
    sortCombo->addItems( { "Rate", "Age", "Score", "Delay", "Country" } );
    sortCombo->setCurrentIndex( 0 );

    hbox->addWidget( sortCombo );
    group->setLayout( hbox );
    layout->addWidget( group );
}

void
MirrorlistPage::setupSettingsSection( QVBoxLayout* layout )
{
    auto* hbox = new QHBoxLayout();

    // Max fresh mirrors
    auto* mirrorLabel = new QLabel( "Max Fresh Mirrors:" );
    mirrorSpin = new QSpinBox();
    mirrorSpin->setRange( HelperProtocol::kLatestMin, HelperProtocol::kLatestMax );
    mirrorSpin->setValue( 5 );

    hbox->addWidget( mirrorLabel );
    hbox->addWidget( mirrorSpin );

    // Timeout
    auto* timeoutLabel = new QLabel( "Timeout (s):" );
    timeoutSpin = new QSpinBox();
    timeoutSpin->setRange( HelperProtocol::kDownloadTimeoutMin, HelperProtocol::kDownloadTimeoutMax );
    timeoutSpin->setValue( 10 );

    hbox->addWidget( timeoutLabel );
    hbox->addWidget( timeoutSpin );
    hbox->addStretch();

    layout->addLayout( hbox );
}

void
MirrorlistPage::onCountryToggled( bool checked )
{
    auto* checkbox = qobject_cast< QCheckBox* >( sender() );
    if ( !checkbox )
    {
        return;
    }

    const QString country = checkbox->text();

    if ( checked )
    {
        if ( !selectedCountries.contains( country ) )
        {
            selectedCountries.append( country );
            spdlog::trace( "Country selected: {}", country.toStdString() );
        }
    }
    else
    {
        selectedCountries.removeAll( country );
        spdlog::trace( "Country deselected: {}", country.toStdString() );
    }

    refreshUpdateButton();
    spdlog::trace( "Selected countries: {}", selectedCountries.join( ", " ).toStdString() );
}

void
MirrorlistPage::onUpdateClicked()
{
    // The button is disabled while an update runs; this also covers a queued second click.
    if ( isUpdating() )
    {
        return;
    }
    if ( otherOperationRunning && otherOperationRunning() )
    {
        Q_EMIT toastRequested( tr( "An update is already running" ) );
        return;
    }

    MirrorListParsing::Request request;
    request.countries = selectedCountries;
    if ( httpsCheck->isChecked() )
    {
        request.protocols << "https";
    }
    if ( httpCheck->isChecked() )
    {
        request.protocols << "http";
    }
    request.sort = sortCombo->currentText().toLower();
    request.latest = mirrorSpin->value();
    request.downloadTimeout = timeoutSpin->value();

    const QStringList args = MirrorListParsing::helperArguments( request );
    spdlog::info( "Mirror update started: archer-helper {}", args.join( ' ' ).toStdString() );

    if ( !runner->start( args ) )
    {
        return;
    }

    // Reset the log sub-view and show it
    logTree->clear();
    lineCounter = 0;
    refreshUpdateButton();
    logCloseButton->setEnabled( false );
    logCloseButton->setText( tr( "Updating..." ) );
    stack->setCurrentWidget( logPage );
    appendLogToUI( tr( "Starting reflector..." ), "", "" );

    Q_EMIT toastRequested( tr( "Updating mirror list..." ) );
}

void
MirrorlistPage::processLogLine( const QString& logLine )
{
    lineCounter++;

    if ( logLine.isEmpty() )
    {
        return;
    }

    spdlog::trace( "Processing log line #{}: {}", lineCounter, logLine.left( 100 ).toStdString() );

    const auto parsed = MirrorListParsing::parseLine( logLine );

    if ( parsed.logType == "WARNING" )
    {
        spdlog::warn( "reflector: {}", parsed.server.toStdString() );
    }
    else if ( parsed.logType == "ERROR" )
    {
        spdlog::error( "reflector: {}", parsed.server.toStdString() );
    }
    else
    {
        spdlog::trace( "Parsed -> server: {}, rate: {}, time: {}",
                       parsed.server.toStdString(),
                       parsed.rate.toStdString(),
                       parsed.time.toStdString() );
    }

    appendLogToUI( parsed.server, parsed.rate, parsed.time );
}

void
MirrorlistPage::appendLogToUI( const QString& server, const QString& rate, const QString& time )
{
    spdlog::trace(
        "Appending to UI: {}, {}, {}", server.left( 50 ).toStdString(), rate.toStdString(), time.toStdString() );

    if ( logTree )
    {
        auto* item = new QTreeWidgetItem( logTree );
        item->setText( 0, server );
        item->setText( 1, rate );
        item->setText( 2, time );
        logTree->scrollToItem( item );
    }
    else
    {
        spdlog::error( "appendLogToUI: logTree is nullptr" );
    }
}

void
MirrorlistPage::onUpdateFinished( const ProcessRunner::Result& result )
{
    refreshUpdateButton();

    const QString summary = tr( "Mirror list update %1" ).arg( ProcessRunner::describe( result ) );
    appendLogToUI( summary, "", "" );

    // Enable the Close button now that update is complete
    if ( logCloseButton )
    {
        logCloseButton->setEnabled( true );
        logCloseButton->setText( tr( "Close" ) );
    }

    if ( result.outcome == ProcessRunner::Outcome::Success )
    {
        spdlog::info( "Mirror update finished" );
        Q_EMIT toastRequested( tr( "Mirror list updated" ) );
    }
    else
    {
        spdlog::error( "{}", summary.toStdString() );
        Q_EMIT toastRequested( summary );
    }
    Q_EMIT updateFinished();
}
