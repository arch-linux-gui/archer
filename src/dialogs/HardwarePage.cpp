#include "HardwarePage.h"
#include "AppPalette.h"
#include "PageChrome.h"
#include "utils/Hardware.h"
#include "utils/Updates.h"

#include <spdlog/spdlog.h>

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QFrame>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

namespace
{

using DriverPlan::Category;
using DriverPlan::Item;
using DriverPlan::Kind;

constexpr int kCopiedLabelMs = 2000;

QLabel*
label( const QString& text, const char* objectName, bool wrap = true )
{
    auto* l = new QLabel( text );
    l->setObjectName( QString::fromLatin1( objectName ) );
    // Everything shown here is either detected (CPU and GPU names from /proc and pci.ids) or
    // built from it: never rich text.
    l->setTextFormat( Qt::PlainText );
    l->setWordWrap( wrap );
    return l;
}

QString
categoryTitle( Category category )
{
    switch ( category )
    {
    case Category::Microcode:
        return HardwarePage::tr( "Processor microcode" );
    case Category::Graphics:
        return HardwarePage::tr( "Graphics" );
    case Category::HybridGraphics:
        return HardwarePage::tr( "Hybrid graphics" );
    case Category::VirtualMachine:
        return HardwarePage::tr( "Virtual machine" );
    }
    return { };
}

QString
virtualMachineName( const HardwareInfo::Machine& machine )
{
    using HardwareInfo::Virtualization;
    switch ( machine.virtualization )
    {
    case Virtualization::Kvm:
        return QStringLiteral( "KVM" );
    case Virtualization::VirtualBox:
        return QStringLiteral( "VirtualBox" );
    case Virtualization::VMware:
        return QStringLiteral( "VMware" );
    case Virtualization::HyperV:
        return QStringLiteral( "Hyper-V" );
    case Virtualization::Other:
    case Virtualization::None:
        break;
    }
    return machine.virtualizationName;
}

QString
joined( const QStringList& names )
{
    return names.join( QStringLiteral( ", " ) );
}

HardwarePage::Scan
detectAll()
{
    HardwarePage::Scan scan;
    scan.machine = Hardware::detect();
    scan.state = Hardware::readSystemState();
    scan.plan = DriverPlan::recommend( scan.machine, scan.state );
    return scan;
}

}  // namespace

HardwarePage::HardwarePage( bool dark, QWidget* parent )
    : QWidget( parent )
    , dark( dark )
    , scanWatcher( new QFutureWatcher< Scan >( this ) )
    , runner( new Updates::Runner( this ) )
{
    connect( scanWatcher,
             &QFutureWatcherBase::finished,
             this,
             [ this ]()
             {
                 setScanning( false );
                 showScan( scanWatcher->result() );
             } );
    connect( runner,
             &Updates::Runner::lineOutput,
             this,
             [ this ]( const QString& line )
             {
                 log->appendPlainText( line );
                 log->verticalScrollBar()->setValue( log->verticalScrollBar()->maximum() );
             } );
    connect( runner, &Updates::Runner::finished, this, &HardwarePage::onApplyFinished );

    auto* outer = new QVBoxLayout( this );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    stack = new QStackedWidget( this );
    overview = buildOverview();
    logView = buildLogView();
    stack->addWidget( overview );
    stack->addWidget( logView );
    outer->addWidget( stack, 1 );

    applyTheme( dark );
    refreshButtons();
}

QWidget*
HardwarePage::buildOverview()
{
    auto* page = new QWidget();
    auto* outer = new QVBoxLayout( page );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    const auto header = PageChrome::buildSubHeader( tr( "Hardware and Drivers" ), AppPalette::forSystem( dark ), page );
    overviewHeader = header.widget;
    connect( header.backButton, &QPushButton::clicked, this, &HardwarePage::backRequested );
    outer->addWidget( header.widget );

    auto* scroll = new QScrollArea();
    scroll->setObjectName( "hwScroll" );
    scroll->setWidgetResizable( true );
    scroll->setFrameShape( QFrame::NoFrame );
    scroll->setHorizontalScrollBarPolicy( Qt::ScrollBarAlwaysOff );
    scroll->setMinimumHeight( 400 );

    auto* content = new QWidget();
    content->setObjectName( "hwScrollContent" );
    resultsLayout = new QVBoxLayout( content );
    resultsLayout->setContentsMargins( 18, 14, 18, 14 );
    resultsLayout->setSpacing( 10 );

    restartBanner = label( tr( "Restart your computer to use the new drivers." ), "hwRestartBanner" );
    restartBanner->setAlignment( Qt::AlignCenter );
    restartBanner->hide();
    resultsLayout->addWidget( restartBanner );

    busyLabel = label( tr( "Detecting hardware..." ), "hwSecondary" );
    busyLabel->setAlignment( Qt::AlignCenter );
    busyLabel->hide();
    resultsLayout->addWidget( busyLabel );
    resultsLayout->addStretch( 1 );

    scroll->setWidget( content );
    outer->addWidget( scroll, 1 );

    auto* buttons = new QHBoxLayout();
    buttons->setContentsMargins( 18, 12, 18, 12 );
    buttons->setSpacing( 10 );

    copyButton = new QPushButton( tr( "Copy for bug reports" ) );
    copyButton->setFocusPolicy( Qt::NoFocus );
    copyButton->setToolTip( tr( "Copies a plain-text summary of the hardware and drivers to the clipboard" ) );
    connect( copyButton, &QPushButton::clicked, this, &HardwarePage::copySummary );

    copiedLabel = label( tr( "Copied" ), "hwSecondary", false );
    copiedLabel->hide();

    rescanButton = new QPushButton( tr( "Rescan" ) );
    rescanButton->setFocusPolicy( Qt::NoFocus );
    connect( rescanButton, &QPushButton::clicked, this, &HardwarePage::rescan );

    applyButton = new QPushButton( tr( "Apply" ) );
    applyButton->setObjectName( "primaryButton" );
    applyButton->setFocusPolicy( Qt::NoFocus );
    connect( applyButton, &QPushButton::clicked, this, &HardwarePage::onApplyClicked );

    buttons->addWidget( copyButton );
    buttons->addWidget( copiedLabel );
    buttons->addStretch( 1 );
    buttons->addWidget( rescanButton );
    buttons->addWidget( applyButton );
    outer->addLayout( buttons );

    return page;
}

QWidget*
HardwarePage::buildLogView()
{
    auto* page = new QWidget();
    auto* outer = new QVBoxLayout( page );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    const auto header = PageChrome::buildSubHeader( tr( "Applying Drivers" ), AppPalette::forSystem( dark ), page );
    logHeader = header.widget;
    connect( header.backButton, &QPushButton::clicked, this, &HardwarePage::showOverview );
    outer->addWidget( header.widget );

    auto* content = new QWidget();
    auto* layout = new QVBoxLayout( content );
    layout->setContentsMargins( 12, 10, 12, 10 );
    layout->setSpacing( 8 );

    logStatus = label( QString(), "hwLogStatus" );
    layout->addWidget( logStatus );

    log = new QPlainTextEdit();
    log->setObjectName( "logView" );
    log->setReadOnly( true );
    log->setLineWrapMode( QPlainTextEdit::WidgetWidth );
    layout->addWidget( log, 1 );
    outer->addWidget( content, 1 );

    auto* buttons = new QHBoxLayout();
    buttons->setContentsMargins( 18, 12, 18, 12 );
    logCloseButton = new QPushButton( tr( "Applying..." ) );
    logCloseButton->setObjectName( "primaryButton" );
    logCloseButton->setFocusPolicy( Qt::NoFocus );
    logCloseButton->setEnabled( false );
    connect( logCloseButton, &QPushButton::clicked, this, &HardwarePage::showOverview );
    buttons->addWidget( logCloseButton );
    outer->addLayout( buttons );

    return page;
}

void
HardwarePage::showOverview()
{
    stack->setCurrentWidget( overview );
    if ( !scanned && !scanning )
    {
        rescan();
    }
}

void
HardwarePage::applyTheme( bool isDark )
{
    dark = isDark;
    const auto& palette = AppPalette::forSystem( dark );
    const QString card = dark ? QStringLiteral( "#32353b" ) : QStringLiteral( "#ffffff" );
    const QString warning = dark ? QStringLiteral( "#f0b45a" ) : QStringLiteral( "#a35a00" );
    const QString ok = dark ? QStringLiteral( "#7fd18b" ) : QStringLiteral( "#1e7b34" );
    const QString banner = dark ? QStringLiteral( "#3d4a6b" ) : QStringLiteral( "#dbe6ff" );

    setStyleSheet( QString( "QScrollArea#hwScroll, QWidget#hwScrollContent { background: transparent; border: none; }"
                            "QLabel#hwSection { font-size: 12px; font-weight: 600; color: %3; }"
                            "QLabel#hwCategory { font-size: 12px; font-weight: 600; color: %2; }"
                            "QLabel#hwKey { font-size: 13px; color: %2; }"
                            "QLabel#hwValue { font-size: 13px; color: %1; }"
                            "QLabel#hwSecondary { font-size: 12px; color: %2; }"
                            "QLabel#hwPackages { font-size: 12px; color: %2; font-family: monospace; }"
                            "QLabel#hwWarning { font-size: 12px; font-weight: 600; color: %5; }"
                            "QLabel#hwNote { font-size: 12px; color: %5; }"
                            "QLabel#hwInstalled { font-size: 12px; font-weight: 600; color: %6; }"
                            "QLabel#hwRestart { font-size: 12px; color: %3; }"
                            "QLabel#hwRestartBanner { font-size: 14px; font-weight: 600; color: %1; "
                            "background-color: %7; border-radius: 6px; padding: 10px; }"
                            "QLabel#hwLogStatus { font-size: 13px; font-weight: 600; color: %1; }"
                            "QFrame#hwCard { background-color: %4; border: 1px solid %8; border-radius: 8px; }"
                            "QCheckBox#hwItem { font-size: 14px; font-weight: 600; color: %1; }"
                            "QPushButton#hwLinkButton { background: none; border: none; color: %3; font-size: 12px; "
                            "padding: 0; text-align: left; }" )
                       .arg( palette.primaryText,
                             palette.mutedText,
                             palette.accentText,
                             card,
                             warning,
                             ok,
                             banner,
                             palette.dividerColor ) );

    if ( overviewHeader )
    {
        PageChrome::styleSubHeader( overviewHeader, palette );
    }
    if ( logHeader )
    {
        PageChrome::styleSubHeader( logHeader, palette );
    }
}

void
HardwarePage::rescan()
{
    if ( scanning || isApplying() )
    {
        return;
    }
    setScanning( true );
    // Pure file reads (see Hardware.h); nothing here touches `this`.
    scanWatcher->setFuture( QtConcurrent::run( detectAll ) );
}

void
HardwarePage::setScanning( bool isScanning )
{
    scanning = isScanning;
    busyLabel->setVisible( scanning );
    if ( results )
    {
        results->setEnabled( !scanning );
    }
    refreshButtons();
}

void
HardwarePage::showScan( const Scan& scan )
{
    scanned = true;
    current = scan;
    rows.clear();
    if ( results )
    {
        results->deleteLater();
        results = nullptr;
    }

    results = new QWidget();
    auto* layout = new QVBoxLayout( results );
    layout->setContentsMargins( 0, 0, 0, 0 );
    layout->setSpacing( 10 );
    layout->addWidget( buildHardwareSection( scan ) );
    layout->addWidget( buildDriversSection( scan ) );

    // After the banner and the busy label, before the stretch.
    resultsLayout->insertWidget( resultsLayout->count() - 1, results );
    restartBanner->setVisible( restartPending );

    spdlog::debug( "Hardware page: {} GPU(s), {} driver item(s)", scan.machine.gpus.size(), scan.plan.items.size() );
    refreshButtons();
}

QWidget*
HardwarePage::buildHardwareSection( const Scan& scan )
{
    const auto& machine = scan.machine;

    auto* section = new QWidget();
    auto* layout = new QVBoxLayout( section );
    layout->setContentsMargins( 0, 0, 0, 0 );
    layout->setSpacing( 6 );
    layout->addWidget( label( tr( "Hardware" ), "hwSection" ) );

    auto* card = new QFrame();
    card->setObjectName( "hwCard" );
    auto* grid = new QGridLayout( card );
    grid->setContentsMargins( 12, 10, 12, 10 );
    grid->setHorizontalSpacing( 14 );
    grid->setVerticalSpacing( 8 );
    grid->setColumnStretch( 1, 1 );

    int row = 0;
    const auto addRow = [ & ]( const QString& key, QWidget* value )
    {
        auto* keyLabel = label( key, "hwKey", false );
        grid->addWidget( keyLabel, row, 0, Qt::AlignTop );
        grid->addWidget( value, row, 1 );
        ++row;
    };
    const auto stacked = []( std::initializer_list< QLabel* > labels )
    {
        auto* w = new QWidget();
        auto* l = new QVBoxLayout( w );
        l->setContentsMargins( 0, 0, 0, 0 );
        l->setSpacing( 2 );
        for ( auto* label : labels )
        {
            l->addWidget( label );
        }
        return w;
    };

    const auto& cpu = machine.cpu;
    const QString vendor = Hardware::cpuVendorName( cpu.vendor );
    const QString cpuDetails = cpu.threads == 1 ? tr( "%1, 1 thread" ).arg( vendor )
                                                : tr( "%1, %2 threads" ).arg( vendor, QString::number( cpu.threads ) );
    addRow( tr( "Processor" ),
            stacked( { label( cpu.model.isEmpty() ? tr( "Unknown processor" ) : cpu.model, "hwValue" ),
                       label( cpuDetails, "hwSecondary" ) } ) );

    if ( machine.gpus.isEmpty() )
    {
        addRow( tr( "Graphics" ), label( tr( "No graphics card found" ), "hwValue" ) );
    }
    for ( qsizetype i = 0; i < machine.gpus.size(); ++i )
    {
        const auto& gpu = machine.gpus.at( i );
        QLabel* driver = gpu.kernelDriver.isEmpty()
            ? label( tr( "No driver loaded" ), "hwWarning" )
            : label( tr( "Driver in use: %1" ).arg( gpu.kernelDriver ), "hwSecondary" );
        addRow( i == 0 ? tr( "Graphics" ) : QString(), stacked( { label( gpu.name, "hwValue" ), driver } ) );
    }
    if ( Hardware::hasHybridGraphics( machine ) )
    {
        addRow( QString(),
                label( tr( "Hybrid graphics: apps use the power-saving chip unless told otherwise" ), "hwSecondary" ) );
    }

    addRow( tr( "Memory" ), label( Hardware::formatMemory( machine.memoryKiB ), "hwValue" ) );

    if ( machine.virtualization != HardwareInfo::Virtualization::None )
    {
        const QString name = virtualMachineName( machine );
        addRow( tr( "System" ),
                label( name.isEmpty() ? tr( "Running in a virtual machine" )
                                      : tr( "Running in a %1 virtual machine" ).arg( name ),
                       "hwValue" ) );
    }

    layout->addWidget( card );
    return section;
}

QWidget*
HardwarePage::buildDriversSection( const Scan& scan )
{
    auto* section = new QWidget();
    auto* layout = new QVBoxLayout( section );
    layout->setContentsMargins( 0, 0, 0, 0 );
    layout->setSpacing( 6 );
    layout->addWidget( label( tr( "Drivers" ), "hwSection" ) );

    if ( scan.plan.items.isEmpty() )
    {
        layout->addWidget(
            label( tr( "Nothing to install or remove: no drivers are needed for this hardware." ), "hwSecondary" ) );
        return section;
    }

    for ( const auto category :
          { Category::Microcode, Category::Graphics, Category::HybridGraphics, Category::VirtualMachine } )
    {
        bool first = true;
        for ( const auto& item : scan.plan.items )
        {
            if ( item.category != category )
            {
                continue;
            }
            if ( first )
            {
                auto* title = label( categoryTitle( category ), "hwCategory" );
                title->setContentsMargins( 2, 4, 0, 0 );
                layout->addWidget( title );
                first = false;
            }
            layout->addWidget( buildItemRow( item ) );
        }
    }
    return section;
}

QWidget*
HardwarePage::buildItemRow( const Item& item )
{
    auto* card = new QFrame();
    card->setObjectName( "hwCard" );
    auto* layout = new QVBoxLayout( card );
    layout->setContentsMargins( 12, 10, 12, 10 );
    layout->setSpacing( 4 );

    auto* top = new QHBoxLayout();
    auto* box = new QCheckBox( item.title );
    box->setObjectName( "hwItem" );
    box->setFocusPolicy( Qt::NoFocus );
    top->addWidget( box, 1 );

    if ( item.alreadySatisfied )
    {
        // An installed item is shown switched on, but can't be switched off here.
        box->setChecked( item.kind == Kind::Install );
        box->setEnabled( false );
        top->addWidget(
            label( item.kind == Kind::Install ? tr( "Installed" ) : tr( "Nothing to do" ), "hwInstalled", false ) );
    }
    else if ( !item.installable )
    {
        box->setChecked( false );
        box->setEnabled( false );
    }
    else
    {
        box->setChecked( item.recommended );
        if ( item.recommended )
        {
            top->addWidget( label( tr( "Recommended" ), "hwSecondary", false ) );
        }
    }
    layout->addLayout( top );

    layout->addWidget( label( item.reason, "hwSecondary" ) );

    const QString verb = item.kind == Kind::Install ? tr( "Installs: %1" ) : tr( "Removes: %1" );
    layout->addWidget( label( verb.arg( joined( item.packages ) ), "hwPackages" ) );
    if ( !item.replaces.isEmpty() )
    {
        layout->addWidget( label( tr( "Replaces: %1" ).arg( joined( item.replaces ) ), "hwPackages" ) );
    }
    if ( !item.services.isEmpty() )
    {
        layout->addWidget( label( tr( "Enables: %1" ).arg( joined( item.services ) ), "hwPackages" ) );
    }
    if ( item.needsReboot && !item.alreadySatisfied )
    {
        layout->addWidget( label( tr( "Restart needed afterwards" ), "hwRestart" ) );
    }

    if ( !item.installable && !item.alreadySatisfied )
    {
        layout->addWidget( label( item.note, "hwNote" ) );
        if ( item.needsChaoticAur )
        {
            auto* open = new QPushButton( tr( "Open Explorer (Settings tab)" ) );
            open->setObjectName( "hwLinkButton" );
            open->setCursor( Qt::PointingHandCursor );
            open->setFocusPolicy( Qt::NoFocus );
            const bool found = !QStandardPaths::findExecutable( QStringLiteral( "explorer" ) ).isEmpty();
            open->setEnabled( found );
            if ( !found )
            {
                open->setToolTip( tr( "Explorer is not installed" ) );
            }
            connect( open, &QPushButton::clicked, this, &HardwarePage::openExplorer );
            layout->addWidget( open, 0, Qt::AlignLeft );
        }
    }

    if ( !item.alreadySatisfied && item.installable )
    {
        rows.append( { box, item } );
        connect( box, &QCheckBox::toggled, this, &HardwarePage::refreshButtons );
    }
    return card;
}

QList< Item >
HardwarePage::checkedItems() const
{
    QList< Item > items;
    for ( const auto& row : rows )
    {
        if ( row.box->isChecked() )
        {
            items << row.item;
        }
    }
    return items;
}

void
HardwarePage::refreshButtons()
{
    const bool busy = scanning || isApplying();
    applyButton->setEnabled( !busy && !DriverPlan::changes( checkedItems() ).isEmpty() );
    rescanButton->setEnabled( !busy );
    copyButton->setEnabled( scanned && !scanning );
}

bool
HardwarePage::isApplying() const
{
    return runner->isRunning();
}

void
HardwarePage::setOtherOperationRunning( std::function< bool() > check )
{
    otherOperationRunning = std::move( check );
}

QString
HardwarePage::confirmationText( const DriverPlan::Changes& changes )
{
    QStringList parts;
    if ( !changes.remove.isEmpty() )
    {
        parts << tr( "Remove: %1" ).arg( joined( changes.remove ) );
    }
    if ( !changes.install.isEmpty() )
    {
        parts << tr( "Install: %1" ).arg( joined( changes.install ) );
    }
    if ( !changes.enable.isEmpty() )
    {
        parts << tr( "Enable: %1" ).arg( joined( changes.enable ) );
    }

    QStringList commands;
    if ( !changes.remove.isEmpty() )
    {
        commands << QStringLiteral( "pacman -Rns --noconfirm -- %1" ).arg( changes.remove.join( ' ' ) );
    }
    if ( !changes.install.isEmpty() )
    {
        commands << QStringLiteral( "pacman -Syu --needed --noconfirm -- %1" ).arg( changes.install.join( ' ' ) );
    }
    if ( DriverPlan::touchesMicrocode( changes ) )
    {
        commands << tr( "grub-mkconfig -o /boot/grub/grub.cfg (if GRUB is installed)" );
    }
    if ( !changes.enable.isEmpty() )
    {
        commands << QStringLiteral( "systemctl enable -- %1" ).arg( changes.enable.join( ' ' ) );
    }

    QString text = parts.join( QLatin1Char( '\n' ) );
    text += QStringLiteral( "\n\n" ) + tr( "Archer will run, as root:" ) + QLatin1Char( '\n' )
        + commands.join( QLatin1Char( '\n' ) );
    if ( !changes.install.isEmpty() )
    {
        text += QStringLiteral( "\n\n" )
            + tr( "Installing also updates the whole system (-Syu), as Arch requires; pacman uses -Syyu instead "
                  "if the mirror list changed since the last update." );
    }
    return text;
}

void
HardwarePage::onApplyClicked()
{
    if ( isApplying() || scanning )
    {
        return;
    }
    if ( otherOperationRunning && otherOperationRunning() )
    {
        Q_EMIT toastRequested( tr( "An update is already running" ) );
        return;
    }
    const QList< Item > items = checkedItems();
    const auto changes = DriverPlan::changes( items );
    if ( changes.isEmpty() )
    {
        return;
    }

    // Window-modal and asynchronous (open(), not exec()): no nested event loop.
    auto* box = new QMessageBox( QMessageBox::Question,
                                 tr( "Apply driver changes?" ),
                                 confirmationText( changes ),
                                 QMessageBox::Ok | QMessageBox::Cancel,
                                 this );
    box->setTextFormat( Qt::PlainText );
    box->button( QMessageBox::Ok )->setText( tr( "Apply" ) );
    box->setDefaultButton( QMessageBox::Cancel );
    box->setAttribute( Qt::WA_DeleteOnClose );
    connect( box,
             &QMessageBox::finished,
             this,
             [ this, items ]( int answer )
             {
                 if ( answer == QMessageBox::Ok )
                 {
                     startApply( items );
                 }
             } );
    box->open();
}

void
HardwarePage::startApply( const QList< Item >& items )
{
    // The state may have changed while the dialog was open.
    if ( isApplying() || scanning || ( otherOperationRunning && otherOperationRunning() ) )
    {
        Q_EMIT toastRequested( tr( "An update is already running" ) );
        return;
    }
    const QStringList args = DriverPlan::helperArgs( items );
    if ( args.isEmpty() )
    {
        return;
    }
    spdlog::info( "Driver changes started: archer-helper {}", args.join( ' ' ).toStdString() );
    if ( !runner->start( args ) )
    {
        return;
    }

    appliedNeedsRestart
        = std::any_of( items.begin(), items.end(), []( const Item& item ) { return item.needsReboot; } );
    log->clear();
    logStatus->setText( tr( "Applying driver changes. This can take a while; keep Archer open." ) );
    logCloseButton->setEnabled( false );
    logCloseButton->setText( tr( "Applying..." ) );
    stack->setCurrentWidget( logView );
    refreshButtons();
    Q_EMIT toastRequested( tr( "Applying driver changes..." ) );
}

void
HardwarePage::onApplyFinished( const ProcessRunner::Result& result )
{
    const QString summary = tr( "Driver changes %1" ).arg( ProcessRunner::describe( result ) );
    log->appendPlainText( summary );
    logCloseButton->setEnabled( true );
    logCloseButton->setText( tr( "Close" ) );

    if ( result.outcome == ProcessRunner::Outcome::Success )
    {
        spdlog::info( "Driver changes finished" );
        restartPending = restartPending || appliedNeedsRestart;
        logStatus->setText( restartPending ? tr( "Done. Restart your computer to use the new drivers." )
                                           : tr( "Done." ) );
        Q_EMIT toastRequested( tr( "Driver changes applied" ) );
    }
    else
    {
        spdlog::error( "{}", summary.toStdString() );
        logStatus->setText( summary );
        Q_EMIT toastRequested( summary );
    }

    refreshButtons();
    // Whatever happened, show what is installed now. The log view stays until the user closes it.
    rescan();
    Q_EMIT applyFinished();
}

void
HardwarePage::copySummary()
{
    if ( !scanned )
    {
        return;
    }
    QApplication::clipboard()->setText( Hardware::summaryText( current.machine, current.state ) );
    copiedLabel->show();
    QTimer::singleShot( kCopiedLabelMs, copiedLabel, &QLabel::hide );
}

void
HardwarePage::openExplorer()
{
    // Explorer has no command-line option for its Settings tab; the user opens it there.
    const QString explorer = QStandardPaths::findExecutable( QStringLiteral( "explorer" ) );
    if ( explorer.isEmpty() || !QProcess::startDetached( explorer, { } ) )
    {
        Q_EMIT toastRequested( tr( "Could not start Explorer" ) );
        return;
    }
    Q_EMIT toastRequested( tr( "Opening Explorer: enable Chaotic-AUR in its Settings tab" ) );
}
