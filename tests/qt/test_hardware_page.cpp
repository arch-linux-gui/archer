// HardwarePage with hand-built scans: the rows it shows for a plan, which are checked, and the
// confirmation text. Nothing is detected (showOverview()/rescan() are never called) and Apply is
// never confirmed, so neither the real hardware nor pkexec is involved. Runs offscreen.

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

// An AMD desktop with a GTX 1080 still on the current driver (which dropped Pascal) and a second,
// driverless card; nvidia-prime and intel-ucode are installed.
HardwarePage::Scan
pascalScan( bool chaoticAur )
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
    scan.plan = DriverPlan::recommend( scan.machine, scan.state );
    return scan;
}

QList< QCheckBox* >
itemBoxes( const HardwarePage& page )
{
    return page.findChildren< QCheckBox* >( QStringLiteral( "hwItem" ) );
}

QCheckBox*
boxTitled( const HardwarePage& page, const QString& title )
{
    for ( auto* box : itemBoxes( page ) )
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
ids( const QList< DriverPlan::Item >& items )
{
    QStringList out;
    for ( const auto& item : items )
    {
        out << item.id;
    }
    return out;
}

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
        QVERIFY( hasLabel( page, "No driver loaded" ) );
        QVERIFY( hasLabel( page, "Driver in use: amdgpu" ) );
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
        HardwarePage page( false );
        page.showScan( scan );
        QVERIFY( hasLabel( page, "Running in a KVM virtual machine" ) );
    }

    void oneRowPerItemRecommendedChecked()
    {
        const auto scan = pascalScan( true );
        HardwarePage page( true );
        page.showScan( scan );

        QCOMPARE( itemBoxes( page ).size(), scan.plan.items.size() );
        QStringList recommended;
        for ( const auto& item : scan.plan.items )
        {
            auto* box = boxTitled( page, item.title );
            QVERIFY2( box, qPrintable( item.id ) );
            if ( item.alreadySatisfied )
            {
                // Shown switched on ("Installed"), but not part of what Apply does.
                QVERIFY( !box->isEnabled() );
                QVERIFY( box->isChecked() );
                continue;
            }
            QCOMPARE( box->isChecked(), item.recommended );
            if ( item.recommended )
            {
                recommended << item.id;
            }
        }
        QCOMPARE( ids( page.checkedItems() ), recommended );
        QVERIFY( recommended.contains( "nvidia-580xx" ) );
        QVERIFY( recommended.contains( "microcode-amd" ) );

        QVERIFY( hasLabel( page, "Replaces: nvidia-open, nvidia-utils, nvidia-settings, nvidia-prime" ) );
        QVERIFY( hasLabel( page, "Removes: intel-ucode" ) );
        QVERIFY( hasLabel( page, "Restart needed afterwards" ) );

        auto* apply = buttonTitled( page, "Apply" );
        QVERIFY( apply );
        QVERIFY( apply->isEnabled() );
        for ( auto* box : itemBoxes( page ) )
        {
            box->setChecked( false );
        }
        QVERIFY( !apply->isEnabled() );
        QVERIFY( page.checkedItems().isEmpty() );
    }

    void satisfiedItemsAreInstalledAndDisabled()
    {
        auto scan = pascalScan( true );
        scan.state.installedPackages << "amd-ucode";
        scan.plan = DriverPlan::recommend( scan.machine, scan.state );
        HardwarePage page( true );
        page.showScan( scan );

        auto* box = boxTitled( page, "AMD processor microcode" );
        QVERIFY( box );
        QVERIFY( !box->isEnabled() );
        QVERIFY( hasLabel( page, "Installed" ) );
        QVERIFY( !ids( page.checkedItems() ).contains( "microcode-amd" ) );
    }

    void uninstallableItemsExplainWhy()
    {
        HardwarePage page( true );
        page.showScan( pascalScan( false ) );

        auto* box = boxTitled( page, "NVIDIA 580 legacy driver" );
        QVERIFY( box );
        QVERIFY( !box->isEnabled() );
        QVERIFY( !box->isChecked() );
        QVERIFY( buttonTitled( page, "Open Explorer (Settings tab)" ) );
        const auto labels = page.findChildren< QLabel* >( "hwNote" );
        QCOMPARE( labels.size(), 1 );
        QVERIFY( labels.front()->text().contains( "Chaotic-AUR" ) );
        QVERIFY( !ids( page.checkedItems() ).contains( "nvidia-580xx" ) );
    }

    void rescanResultReplacesRows()
    {
        HardwarePage page( true );
        page.showScan( pascalScan( true ) );
        const auto before = itemBoxes( page ).size();
        page.showScan( pascalScan( true ) );
        QCoreApplication::sendPostedEvents( nullptr, QEvent::DeferredDelete );
        QCOMPARE( itemBoxes( page ).size(), before );
    }

    void confirmationListsChangesAndCommands()
    {
        HardwarePage page( true );
        page.showScan( pascalScan( true ) );
        // Removing the other vendor's microcode is offered, not recommended.
        auto* intel = boxTitled( page, "Remove intel-ucode" );
        QVERIFY( intel );
        QVERIFY( !intel->isChecked() );
        intel->setChecked( true );
        const QString text = HardwarePage::confirmationText( DriverPlan::changes( page.checkedItems() ) );

        QVERIFY2( text.contains( "Remove: intel-ucode, nvidia-open, nvidia-utils, nvidia-settings, nvidia-prime" ),
                  qPrintable( text ) );
        QVERIFY2( text.contains( "Install: amd-ucode, nvidia-580xx-dkms, nvidia-580xx-utils, nvidia-580xx-settings, "
                                 "linux-headers, nvidia-prime" ),
                  qPrintable( text ) );
        QVERIFY( text.contains(
            "pacman -Rns --noconfirm -- intel-ucode nvidia-open nvidia-utils nvidia-settings nvidia-prime" ) );
        QVERIFY( text.contains( "pacman -Syu --needed --noconfirm -- amd-ucode nvidia-580xx-dkms" ) );
        QVERIFY( text.contains( "grub-mkconfig -o /boot/grub/grub.cfg" ) );
        QVERIFY( !text.contains( "systemctl" ) );
    }

    void confirmationForServices()
    {
        DriverPlan::Changes changes;
        changes.install = { "open-vm-tools" };
        changes.enable = { "vmtoolsd.service", "vmware-vmblock-fuse.service" };
        const QString text = HardwarePage::confirmationText( changes );
        QVERIFY( text.contains( "Enable: vmtoolsd.service, vmware-vmblock-fuse.service" ) );
        QVERIFY( text.contains( "systemctl enable -- vmtoolsd.service vmware-vmblock-fuse.service" ) );
        QVERIFY( !text.contains( "pacman -Rns" ) );
        QVERIFY( !text.contains( "grub-mkconfig" ) );
    }

    void applyIsGuardedByOtherOperations()
    {
        HardwarePage page( true );
        page.showScan( pascalScan( true ) );
        page.setOtherOperationRunning( [] { return true; } );
        QStringList toasts;
        connect( &page, &HardwarePage::toastRequested, this, [ & ]( const QString& t ) { toasts << t; } );
        buttonTitled( page, "Apply" )->click();
        QCOMPARE( toasts, QStringList { "An update is already running" } );
        QVERIFY( !page.isApplying() );
    }
};

QTEST_MAIN( TestHardwarePage )
#include "test_hardware_page.moc"
