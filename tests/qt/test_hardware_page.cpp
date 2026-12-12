// HardwarePage with hand-built scans: the status it shows, the options, which can be checked, and
// what "Install with Explorer" and "Enable Chaotic-AUR in Explorer" would start. Nothing is
// detected (showOverview()/rescan() are never called) and Explorer is never started: a fake
// launcher records the command line. Runs offscreen.

#include "dialogs/HardwarePage.h"
#include "utils/DriverPlan.h"

#include <QCheckBox>
#include <QLabel>
#include <QPushButton>
#include <QTest>

#include <algorithm>

using namespace HardwareInfo;

namespace
{

const QString kExplorer = QStringLiteral( "/usr/bin/explorer" );

Gpu
gpu( GpuVendor vendor, std::uint16_t vendorId, std::uint16_t deviceId, const QString& name, const QString& driver )
{
    Gpu g;
    g.vendor = vendor;
    g.vendorId = vendorId;
    g.deviceId = deviceId;
    g.name = name;
    g.kernelDriver = driver;
    return g;
}

HardwarePage::Scan
finish( HardwarePage::Scan scan, bool explorer = true )
{
    scan.plan = DriverPlan::describe( scan.machine, scan.state );
    scan.explorerPath = explorer ? kExplorer : QString();
    return scan;
}

// An AMD desktop with a GTX 1080 (which the current driver dropped) still on nvidia-open, and a
// Radeon; intel-ucode is installed but not amd-ucode.
HardwarePage::Scan
pascalScan( bool chaoticAur, bool explorer = true )
{
    HardwarePage::Scan scan;
    scan.machine.cpu.vendor = CpuVendor::Amd;
    scan.machine.cpu.model = QStringLiteral( "AMD Ryzen 7 5800X 8-Core Processor" );
    scan.machine.cpu.threads = 16;
    scan.machine.gpus = {
        gpu( GpuVendor::Nvidia, 0x10de, 0x1B80, QStringLiteral( "NVIDIA Corporation GP104 [GeForce GTX 1080]" ), { } ),
        gpu( GpuVendor::Amd, 0x1002, 0x73BF, QStringLiteral( "AMD Navi 21 [Radeon RX 6800]" ), "amdgpu" ),
    };
    scan.machine.memoryKiB = 32ULL * 1024 * 1024;
    scan.state.installedPackages
        = { "nvidia-open", "nvidia-utils", "nvidia-settings", "nvidia-prime", "intel-ucode", "mesa" };
    scan.state.kernels = { "linux" };
    scan.state.multilibEnabled = false;
    scan.state.chaoticAurEnabled = chaoticAur;
    return finish( scan, explorer );
}

// An Intel laptop with an RTX 3060 on nouveau and nvidia-open installed (not booted with it yet).
HardwarePage::Scan
hybridScan()
{
    HardwarePage::Scan scan;
    scan.machine.cpu.vendor = CpuVendor::Intel;
    scan.machine.cpu.model = QStringLiteral( "13th Gen Intel(R) Core(TM) i7-13700H" );
    scan.machine.cpu.threads = 20;
    scan.machine.gpus = {
        gpu( GpuVendor::Intel,
             0x8086,
             0xA7A0,
             QStringLiteral( "Intel Corporation Raptor Lake-P [Iris Xe Graphics]" ),
             "i915" ),
        gpu( GpuVendor::Nvidia,
             0x10de,
             0x2520,
             QStringLiteral( "NVIDIA Corporation GA106M [GeForce RTX 3060 Mobile / Max-Q]" ),
             "nouveau" ),
    };
    scan.machine.memoryKiB = 16ULL * 1024 * 1024;
    scan.state.installedPackages
        = { "intel-ucode", "mesa", "vulkan-intel", "nvidia-open", "nvidia-utils", "nvidia-settings" };
    scan.state.kernels = { "linux" };
    scan.state.multilibEnabled = true;
    scan.state.chaoticAurEnabled = true;
    return finish( scan );
}

QList< QCheckBox* >
optionBoxes( const HardwarePage& page )
{
    return page.findChildren< QCheckBox* >( QStringLiteral( "hwItem" ) );
}

QCheckBox*
boxTitled( const HardwarePage& page, const QString& title )
{
    for ( auto* box : optionBoxes( page ) )
    {
        if ( box->text() == title )
        {
            return box;
        }
    }
    return nullptr;
}

bool
hasLabel( const HardwarePage& page, const QString& text )
{
    const auto labels = page.findChildren< QLabel* >();
    return std::any_of( labels.begin(), labels.end(), [ & ]( const QLabel* l ) { return l->text() == text; } );
}

bool
hasLabelContaining( const HardwarePage& page, const QString& text )
{
    const auto labels = page.findChildren< QLabel* >();
    return std::any_of( labels.begin(), labels.end(), [ & ]( const QLabel* l ) { return l->text().contains( text ); } );
}

QPushButton*
buttonTitled( const HardwarePage& page, const QString& text )
{
    for ( auto* button : page.findChildren< QPushButton* >() )
    {
        if ( button->text() == text )
        {
            return button;
        }
    }
    return nullptr;
}

QStringList
ids( const QList< DriverPlan::Option >& options )
{
    QStringList out;
    for ( const auto& option : options )
    {
        out << option.id;
    }
    return out;
}

struct Launch
{
    QString program;
    QStringList arguments;
};

}  // namespace

class TestHardwarePage : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void showsTheHardware()
    {
        HardwarePage page( true );
        page.showScan( pascalScan( true ) );

        QVERIFY( hasLabel( page, "AMD Ryzen 7 5800X 8-Core Processor" ) );
        QVERIFY( hasLabel( page, "NVIDIA Corporation GP104 [GeForce GTX 1080]" ) );
        QVERIFY( hasLabel( page, "Driver in use: No driver loaded" ) );
        QVERIFY( hasLabel( page, "Driver in use: amdgpu (open-source driver)" ) );
        QVERIFY( hasLabel( page, "32.0 GiB" ) );
        QVERIFY( !hasLabel( page, "Running in a KVM virtual machine" ) );

        // Detected strings are never interpreted as rich text.
        for ( const auto* label : page.findChildren< QLabel* >() )
        {
            if ( label->objectName().startsWith( "hw" ) )
            {
                QCOMPARE( label->textFormat(), Qt::PlainText );
            }
        }
    }

    void showsTheVirtualMachine()
    {
        auto scan = pascalScan( true );
        scan.machine.virtualization = Virtualization::Kvm;
        scan.machine.virtualizationName = "kvm";
        scan = finish( scan );
        HardwarePage page( false );
        page.showScan( scan );
        QVERIFY( hasLabel( page, "Running in a KVM virtual machine" ) );
        QVERIFY( hasLabelContaining( page, "Virtual machines don't load microcode" ) );
        // The microcode can still be installed.
        QVERIFY( boxTitled( page, "AMD processor microcode" )->isEnabled() );
    }

    void nothingIsCheckedOrRecommended()
    {
        const auto scan = pascalScan( true );
        HardwarePage page( true );
        page.showScan( scan );

        int notInstalled = 0;
        for ( const auto& option : scan.plan.options )
        {
            auto* box = boxTitled( page, option.title );
            if ( option.installed )
            {
                QVERIFY2( !box, qPrintable( option.id ) );
                continue;
            }
            ++notInstalled;
            QVERIFY2( box, qPrintable( option.id ) );
            QVERIFY( !box->isChecked() );
            QCOMPARE( box->isEnabled(), option.available );
        }
        QCOMPARE( optionBoxes( page ).size(), notInstalled );
        QVERIFY( page.checkedOptions().isEmpty() );
        QVERIFY( !hasLabel( page, "Recommended" ) );
        QVERIFY( !hasLabelContaining( page, "Remove" ) );

        auto* install = buttonTitled( page, "Install with Explorer" );
        QVERIFY( install );
        QVERIFY( !install->isEnabled() );
        boxTitled( page, "NVIDIA 580 legacy driver" )->setChecked( true );
        QVERIFY( install->isEnabled() );
        QCOMPARE( ids( page.checkedOptions() ), QStringList { "nvidia-580xx" } );
        boxTitled( page, "NVIDIA 580 legacy driver" )->setChecked( false );
        QVERIFY( !install->isEnabled() );
    }

    void graphicsStatus()
    {
        HardwarePage page( false );
        page.showScan( hybridScan() );

        QVERIFY( hasLabel( page, "Driver in use: nouveau (open-source driver)" ) );
        QVERIFY( hasLabel( page, "Driver in use: i915 (open-source driver)" ) );
        QVERIFY( hasLabel( page, "Installed: nvidia-open, nvidia-utils, nvidia-settings" ) );
        QVERIFY( hasLabelContaining( page, "but not in use. ALG's boot menu has two entries" ) );
        QVERIFY( hasLabel( page, "Mesa provides OpenGL for this card." ) );
    }

    void installedOptionsShowInstalled()
    {
        auto scan = pascalScan( true );
        scan.state.installedPackages << "amd-ucode";
        scan = finish( scan );
        HardwarePage page( true );
        page.showScan( scan );

        QVERIFY( !boxTitled( page, "AMD processor microcode" ) );
        QVERIFY( hasLabel( page, "AMD processor microcode" ) );
        QVERIFY( hasLabel( page, "Installed" ) );
        QVERIFY( !ids( page.checkedOptions() ).contains( "microcode-amd" ) );
    }

    void chaoticAurDisabled()
    {
        HardwarePage page( true );
        QList< Launch > launches;
        page.setLauncher(
            [ & ]( const QString& program, const QStringList& args )
            {
                launches << Launch { program, args };
                return true;
            } );
        page.showScan( pascalScan( false ) );

        auto* box = boxTitled( page, "NVIDIA 580 legacy driver" );
        QVERIFY( box );
        QVERIFY( !box->isEnabled() );
        QVERIFY( !box->isChecked() );
        QVERIFY( hasLabel( page, "Needs the Chaotic-AUR repository, which is not enabled." ) );
        QVERIFY( !ids( page.checkedOptions() ).contains( "nvidia-580xx" ) );

        auto* enable = buttonTitled( page, "Enable Chaotic-AUR in Explorer" );
        QVERIFY( enable );
        QVERIFY( enable->isEnabled() );
        enable->click();
        QCOMPARE( launches.size(), 1 );
        QCOMPARE( launches[ 0 ].program, kExplorer );
        QCOMPARE( launches[ 0 ].arguments, QStringList { "--settings" } );
    }

    void installWithExplorer()
    {
        HardwarePage page( true );
        QList< Launch > launches;
        page.setLauncher(
            [ & ]( const QString& program, const QStringList& args )
            {
                launches << Launch { program, args };
                return true;
            } );
        page.showScan( hybridScan() );

        boxTitled( page, "Vulkan for Intel graphics" )->setChecked( true );
        boxTitled( page, "NVIDIA driver" )->setChecked( true );
        boxTitled( page, "Run apps on the NVIDIA card (prime-run)" )->setChecked( true );
        buttonTitled( page, "Install with Explorer" )->click();

        QCOMPARE( launches.size(), 1 );
        QCOMPARE( launches[ 0 ].program, kExplorer );
        // Only what is missing, in option order: vulkan-intel and the NVIDIA packages are installed.
        QCOMPARE( launches[ 0 ].arguments,
                  ( QStringList { "--install", "lib32-vulkan-intel", "lib32-nvidia-utils", "nvidia-prime" } ) );
        QVERIFY( hasLabel( page, "Explorer opened; finish the installation there, then press Rescan." ) );
    }

    void launchFailureIsReported()
    {
        HardwarePage page( true );
        page.setLauncher( []( const QString&, const QStringList& ) { return false; } );
        QStringList toasts;
        connect( &page, &HardwarePage::toastRequested, this, [ & ]( const QString& t ) { toasts << t; } );
        page.showScan( hybridScan() );
        boxTitled( page, "NVIDIA driver" )->setChecked( true );
        buttonTitled( page, "Install with Explorer" )->click();
        QCOMPARE( toasts, QStringList { "Could not start Explorer" } );
        QVERIFY( !hasLabelContaining( page, "Explorer opened" ) );
    }

    void withoutExplorer()
    {
        HardwarePage page( true );
        QList< Launch > launches;
        page.setLauncher(
            [ & ]( const QString& program, const QStringList& args )
            {
                launches << Launch { program, args };
                return true;
            } );
        page.showScan( pascalScan( false, false ) );

        QVERIFY( hasLabel( page, "Install Explorer (ALG's app store) to install drivers" ) );
        auto* install = buttonTitled( page, "Install with Explorer" );
        boxTitled( page, "AMD processor microcode" )->setChecked( true );
        QVERIFY( !install->isEnabled() );
        install->click();
        QVERIFY( !buttonTitled( page, "Enable Chaotic-AUR in Explorer" )->isEnabled() );
        QVERIFY( launches.isEmpty() );
    }

    void rescanResultReplacesRows()
    {
        HardwarePage page( true );
        page.showScan( pascalScan( true ) );
        const auto before = optionBoxes( page ).size();
        page.showScan( pascalScan( true ) );
        QCoreApplication::sendPostedEvents( nullptr, QEvent::DeferredDelete );
        QCOMPARE( optionBoxes( page ).size(), before );
    }
};

QTEST_MAIN( TestHardwarePage )
#include "test_hardware_page.moc"
