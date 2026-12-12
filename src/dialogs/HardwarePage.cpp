#include "HardwarePage.h"
#include "AppPalette.h"
#include "PageChrome.h"
#include "utils/Hardware.h"

#include <spdlog/spdlog.h>

#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QFrame>
#include <QFutureWatcher>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QScrollArea>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>

namespace
{

using DriverPlan::Category;
using DriverPlan::Option;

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

QFrame*
card( QVBoxLayout*& layout )
{
    auto* frame = new QFrame();
    frame->setObjectName( "hwCard" );
    layout = new QVBoxLayout( frame );
    layout->setContentsMargins( 12, 10, 12, 10 );
    layout->setSpacing( 4 );
    return frame;
}

HardwarePage::Scan
detectAll()
{
    HardwarePage::Scan scan;
    scan.machine = Hardware::detect();
    scan.state = Hardware::readSystemState();
    scan.plan = DriverPlan::describe( scan.machine, scan.state );
    scan.explorerPath = QStandardPaths::findExecutable( QStringLiteral( "explorer" ) );
    return scan;
}

}  // namespace

HardwarePage::HardwarePage( bool dark, QWidget* parent )
    : QWidget( parent )
    , dark( dark )
    , launcher( []( const QString& program, const QStringList& arguments )
                { return QProcess::startDetached( program, arguments ); } )
    , scanWatcher( new QFutureWatcher< Scan >( this ) )
{
    connect( scanWatcher,
             &QFutureWatcherBase::finished,
             this,
             [ this ]()
             {
                 setScanning( false );
                 showScan( scanWatcher->result() );
             } );

    auto* outer = new QVBoxLayout( this );
    outer->setContentsMargins( 0, 0, 0, 0 );
    outer->setSpacing( 0 );

    const auto sub = PageChrome::buildSubHeader( tr( "Hardware and Drivers" ), AppPalette::forSystem( dark ), this );
    header = sub.widget;
    connect( sub.backButton, &QPushButton::clicked, this, &HardwarePage::backRequested );
    outer->addWidget( sub.widget );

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

    busyLabel = label( tr( "Detecting hardware..." ), "hwSecondary" );
    busyLabel->setAlignment( Qt::AlignCenter );
    busyLabel->hide();
    resultsLayout->addWidget( busyLabel );
    resultsLayout->addStretch( 1 );

    scroll->setWidget( content );
    outer->addWidget( scroll, 1 );

    statusLabel = label( QString(), "hwStatus" );
    statusLabel->setContentsMargins( 18, 8, 18, 0 );
    statusLabel->hide();
    outer->addWidget( statusLabel );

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

    installButton = new QPushButton( tr( "Install with Explorer" ) );
    installButton->setObjectName( "primaryButton" );
    installButton->setFocusPolicy( Qt::NoFocus );
    connect( installButton, &QPushButton::clicked, this, &HardwarePage::installWithExplorer );

    buttons->addWidget( copyButton );
    buttons->addWidget( copiedLabel );
    buttons->addStretch( 1 );
    buttons->addWidget( rescanButton );
    buttons->addWidget( installButton );
    outer->addLayout( buttons );

    applyTheme( dark );
    refreshButtons();
}

void
HardwarePage::showOverview()
{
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
    const QString cardBg = dark ? QStringLiteral( "#32353b" ) : QStringLiteral( "#ffffff" );
    const QString warning = dark ? QStringLiteral( "#f0b45a" ) : QStringLiteral( "#a35a00" );
    const QString ok = dark ? QStringLiteral( "#7fd18b" ) : QStringLiteral( "#1e7b34" );

    setStyleSheet( QString( "QScrollArea#hwScroll, QWidget#hwScrollContent { background: transparent; border: none; }"
                            "QLabel#hwSection { font-size: 12px; font-weight: 600; color: %3; }"
                            "QLabel#hwCategory { font-size: 12px; font-weight: 600; color: %2; }"
                            "QLabel#hwKey { font-size: 13px; color: %2; }"
                            "QLabel#hwValue { font-size: 13px; color: %1; }"
                            "QLabel#hwGpuName { font-size: 14px; font-weight: 600; color: %1; }"
                            "QLabel#hwSecondary { font-size: 12px; color: %2; }"
                            "QLabel#hwPackages { font-size: 12px; color: %2; font-family: monospace; }"
                            "QLabel#hwNote { font-size: 12px; color: %5; }"
                            "QLabel#hwInstalled { font-size: 12px; font-weight: 600; color: %6; }"
                            "QLabel#hwRestart { font-size: 12px; color: %3; }"
                            "QLabel#hwStatus { font-size: 13px; color: %1; }"
                            "QLabel#hwItemTitle { font-size: 14px; font-weight: 600; color: %1; }"
                            "QFrame#hwCard { background-color: %4; border: 1px solid %7; border-radius: 8px; }"
                            "QCheckBox#hwItem { font-size: 14px; font-weight: 600; color: %1; }"
                            "QPushButton#hwLinkButton { background: none; border: none; color: %3; font-size: 12px; "
                            "padding: 0; text-align: left; }" )
                       .arg( palette.primaryText,
                             palette.mutedText,
                             palette.accentText,
                             cardBg,
                             warning,
                             ok,
                             palette.dividerColor ) );

    if ( header )
    {
        PageChrome::styleSubHeader( header, palette );
    }
}

void
HardwarePage::rescan()
{
    if ( scanning )
    {
        return;
    }
    setScanning( true );
    // Pure file reads (see Hardware.h) and a PATH lookup; nothing here touches `this`.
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

    // After the busy label, before the stretch.
    resultsLayout->insertWidget( resultsLayout->count() - 1, results );

    statusLabel->clear();
    statusLabel->hide();
    spdlog::debug( "Hardware page: {} GPU(s), {} driver option(s), explorer {}",
                   scan.machine.gpus.size(),
                   scan.plan.options.size(),
                   scan.explorerPath.isEmpty() ? "not found" : scan.explorerPath.toStdString() );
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
        addRow( i == 0 ? tr( "Graphics" ) : QString(), label( machine.gpus.at( i ).name, "hwValue" ) );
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
    const auto& plan = scan.plan;

    auto* section = new QWidget();
    auto* layout = new QVBoxLayout( section );
    layout->setContentsMargins( 0, 0, 0, 0 );
    layout->setSpacing( 6 );
    layout->addWidget( label( tr( "Drivers" ), "hwSection" ) );

    const auto addCategoryTitle = [ & ]( Category category )
    {
        auto* title = label( categoryTitle( category ), "hwCategory" );
        title->setContentsMargins( 2, 4, 0, 0 );
        layout->addWidget( title );
    };
    const auto addOptions = [ & ]( Category category, qsizetype gpuIndex )
    {
        for ( const auto& option : plan.options )
        {
            if ( option.category != category || option.gpuIndex != gpuIndex )
            {
                continue;
            }
            if ( gpuIndex < 0 )
            {
                layout->addWidget( buildOptionRow( option ) );
                continue;
            }
            // Under its GPU's status card, indented so it reads as belonging to it.
            auto* indent = new QWidget();
            auto* indentLayout = new QHBoxLayout( indent );
            indentLayout->setContentsMargins( 18, 0, 0, 0 );
            indentLayout->addWidget( buildOptionRow( option ) );
            layout->addWidget( indent );
        }
    };
    const auto hasOptions = [ & ]( Category category )
    {
        return std::any_of( plan.options.begin(),
                            plan.options.end(),
                            [ category ]( const Option& o ) { return o.category == category; } );
    };

    // Microcode: a note (unknown vendor, virtual machine) and the option for the CPU's vendor.
    if ( !plan.microcodeNote.isEmpty() || hasOptions( Category::Microcode ) )
    {
        addCategoryTitle( Category::Microcode );
        if ( !plan.microcodeNote.isEmpty() )
        {
            auto* note = label( plan.microcodeNote, "hwSecondary" );
            note->setContentsMargins( 2, 0, 0, 0 );
            layout->addWidget( note );
        }
        addOptions( Category::Microcode, -1 );
    }

    // Graphics: each GPU's status, followed by the options for it.
    if ( !scan.machine.gpus.isEmpty() || !plan.graphicsNotes.isEmpty() )
    {
        addCategoryTitle( Category::Graphics );
        for ( qsizetype i = 0; i < scan.machine.gpus.size() && i < plan.gpus.size(); ++i )
        {
            layout->addWidget( buildGpuStatus( scan.machine.gpus.at( i ), plan.gpus.at( i ) ) );
            addOptions( Category::Graphics, i );
        }
        addOptions( Category::Graphics, -1 );
        for ( const auto& note : plan.graphicsNotes )
        {
            auto* l = label( note, "hwSecondary" );
            l->setContentsMargins( 2, 0, 0, 0 );
            layout->addWidget( l );
        }
    }

    for ( const auto category : { Category::HybridGraphics, Category::VirtualMachine } )
    {
        if ( hasOptions( category ) )
        {
            addCategoryTitle( category );
            addOptions( category, -1 );
        }
    }

    if ( scan.explorerPath.isEmpty() )
    {
        layout->addWidget( label( tr( "Install Explorer (ALG's app store) to install drivers" ), "hwNote" ) );
    }
    return section;
}

QWidget*
HardwarePage::buildGpuStatus( const HardwareInfo::Gpu& gpu, const DriverPlan::GpuStatus& status )
{
    QVBoxLayout* layout = nullptr;
    auto* frame = card( layout );
    layout->addWidget( label( gpu.name, "hwGpuName" ) );
    layout->addWidget( label( tr( "Driver in use: %1" ).arg( status.driverInUse ),
                              gpu.kernelDriver.isEmpty() ? "hwNote" : "hwValue" ) );
    if ( !status.installedPackages.isEmpty() )
    {
        layout->addWidget( label( tr( "Installed: %1" ).arg( joined( status.installedPackages ) ), "hwPackages" ) );
    }
    for ( const auto& note : status.notes )
    {
        layout->addWidget( label( note, "hwSecondary" ) );
    }
    return frame;
}

QWidget*
HardwarePage::buildOptionRow( const Option& option )
{
    QVBoxLayout* layout = nullptr;
    auto* frame = card( layout );
    auto* top = new QHBoxLayout();
    QCheckBox* box = nullptr;
    if ( option.installed )
    {
        top->addWidget( label( option.title, "hwItemTitle" ), 1 );
        top->addWidget( label( tr( "Installed" ), "hwInstalled", false ) );
    }
    else
    {
        box = new QCheckBox( option.title );
        box->setObjectName( "hwItem" );
        box->setFocusPolicy( Qt::NoFocus );
        box->setChecked( false );
        box->setEnabled( option.available );
        top->addWidget( box, 1 );
    }
    layout->addLayout( top );

    layout->addWidget( label( option.description, "hwSecondary" ) );
    layout->addWidget( label( tr( "Packages: %1" ).arg( joined( option.packages ) ), "hwPackages" ) );
    if ( !option.installed )
    {
        if ( option.needsRestart )
        {
            layout->addWidget( label( tr( "Restart needed afterwards" ), "hwRestart" ) );
        }
        for ( const auto& note : option.notes )
        {
            layout->addWidget( label( note, option.available ? "hwSecondary" : "hwNote" ) );
        }
    }

    if ( !option.available && option.needsChaoticAur )
    {
        auto* open = new QPushButton( tr( "Enable Chaotic-AUR in Explorer" ) );
        open->setObjectName( "hwLinkButton" );
        open->setCursor( Qt::PointingHandCursor );
        open->setFocusPolicy( Qt::NoFocus );
        open->setEnabled( !current.explorerPath.isEmpty() );
        connect( open, &QPushButton::clicked, this, &HardwarePage::openExplorerSettings );
        layout->addWidget( open, 0, Qt::AlignLeft );
    }

    if ( box && option.available )
    {
        rows.append( { box, option } );
        connect( box, &QCheckBox::toggled, this, &HardwarePage::refreshButtons );
    }
    return frame;
}

QList< Option >
HardwarePage::checkedOptions() const
{
    QList< Option > options;
    for ( const auto& row : rows )
    {
        if ( row.box->isChecked() )
        {
            options << row.option;
        }
    }
    return options;
}

void
HardwarePage::setLauncher( Launcher launch )
{
    launcher = std::move( launch );
}

void
HardwarePage::refreshButtons()
{
    const bool haveExplorer = !current.explorerPath.isEmpty();
    installButton->setEnabled( !scanning && haveExplorer
                               && !DriverPlan::packagesToInstall( checkedOptions() ).isEmpty() );
    installButton->setToolTip( haveExplorer ? QString() : tr( "Explorer is not installed" ) );
    rescanButton->setEnabled( !scanning );
    copyButton->setEnabled( scanned && !scanning );
}

void
HardwarePage::installWithExplorer()
{
    const QStringList args = DriverPlan::explorerInstallArguments( DriverPlan::packagesToInstall( checkedOptions() ) );
    if ( scanning || args.isEmpty() || current.explorerPath.isEmpty() )
    {
        return;
    }
    spdlog::info( "Starting {} {}", current.explorerPath.toStdString(), args.join( ' ' ).toStdString() );
    if ( !launcher( current.explorerPath, args ) )
    {
        Q_EMIT toastRequested( tr( "Could not start Explorer" ) );
        return;
    }
    statusLabel->setText( tr( "Explorer opened; finish the installation there, then press Rescan." ) );
    statusLabel->show();
}

void
HardwarePage::openExplorerSettings()
{
    if ( current.explorerPath.isEmpty() || !launcher( current.explorerPath, DriverPlan::explorerSettingsArguments() ) )
    {
        Q_EMIT toastRequested( tr( "Could not start Explorer" ) );
        return;
    }
    statusLabel->setText( tr( "Explorer opened: enable Chaotic-AUR in its Settings tab, then press Rescan." ) );
    statusLabel->show();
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
