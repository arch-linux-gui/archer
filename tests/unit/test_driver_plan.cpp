#include "utils/DriverPlan.h"

#include <catch2/catch_test_macros.hpp>

#include "DriverPackages.h"
#include "HelperCommands.h"

#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

using namespace HardwareInfo;
using DriverPlan::Item;
using DriverPlan::Kind;
using DriverPlan::NvidiaBranch;
using DriverPlan::Plan;

namespace
{

Gpu
gpu( GpuVendor vendor, std::uint16_t vendorId, std::uint16_t deviceId, bool bootVga = false )
{
    Gpu g;
    g.vendor = vendor;
    g.vendorId = vendorId;
    g.deviceId = deviceId;
    g.bootVga = bootVga;
    return g;
}

Gpu
nvidia( std::uint16_t deviceId )
{
    return gpu( GpuVendor::Nvidia, 0x10de, deviceId );
}

Gpu
intelGpu( std::uint16_t deviceId )
{
    return gpu( GpuVendor::Intel, 0x8086, deviceId, true );
}

Gpu
amdGpu( std::uint16_t deviceId )
{
    return gpu( GpuVendor::Amd, 0x1002, deviceId, true );
}

Machine
machine( CpuVendor cpu, QList< Gpu > gpus, Virtualization virt = Virtualization::None )
{
    Machine m;
    m.cpu.vendor = cpu;
    m.gpus = std::move( gpus );
    m.virtualization = virt;
    return m;
}

SystemState
state( QSet< QString > installed = { }, QStringList kernels = { "linux" }, bool multilib = false, bool chaotic = false )
{
    SystemState s;
    s.installedPackages = std::move( installed );
    s.kernels = std::move( kernels );
    s.multilibEnabled = multilib;
    s.chaoticAurEnabled = chaotic;
    return s;
}

std::optional< Item >
find( const Plan& plan, const QString& id )
{
    for ( const auto& item : plan.items )
    {
        if ( item.id == id )
        {
            return item;
        }
    }
    return std::nullopt;
}

QStringList
ids( const Plan& plan )
{
    QStringList out;
    for ( const auto& item : plan.items )
    {
        out << item.id;
    }
    return out;
}

// Every name a plan emits must be one archer-helper accepts.
void
requireAllowlisted( const Plan& plan )
{
    for ( const auto& item : plan.items )
    {
        INFO( item.id.toStdString() );
        for ( const auto& p : item.packages + item.replaces )
        {
            INFO( p.toStdString() );
            CHECK( DriverPackages::isDriverPackage( p.toStdString() ) );
            CHECK( DriverPlan::candidatePackages().contains( p ) );
        }
        for ( const auto& s : item.services )
        {
            INFO( s.toStdString() );
            CHECK( DriverPackages::isDriverService( s.toStdString() ) );
        }
        CHECK_FALSE( item.title.isEmpty() );
        CHECK_FALSE( item.reason.isEmpty() );
        CHECK_FALSE( item.packages.isEmpty() );
        if ( item.kind == Kind::Remove )
        {
            CHECK( item.replaces.isEmpty() );
            CHECK( item.services.isEmpty() );
        }
    }
}

// Device IDs, from NVIDIA's supportedchips.html, pci.ids and Linux's i915 pciids.h.
constexpr std::uint16_t kRtx4060Laptop = 0x28E0;  // Ada
constexpr std::uint16_t kRtx2080Ti = 0x1E04;  // Turing
constexpr std::uint16_t kGtx1080 = 0x1B80;  // Pascal
constexpr std::uint16_t kGtx780 = 0x1004;  // Kepler
constexpr std::uint16_t kGtx480 = 0x06C0;  // Fermi
constexpr std::uint16_t kRaptorLakeIgpu = 0xA7A0;  // Iris Xe, Raptor Lake-P
constexpr std::uint16_t kHd4000 = 0x0166;  // Ivy Bridge
constexpr std::uint16_t kRx6800 = 0x73BF;

const std::vector< std::pair< const char*, std::function< Plan() > > > kScenarios {
    { "Intel laptop + RTX 4060",
      []
      {
          return DriverPlan::recommend(
              machine( CpuVendor::Intel, { intelGpu( kRaptorLakeIgpu ), nvidia( kRtx4060Laptop ) } ),
              state( { "amd-ucode", "intel-ucode", "nvidia-open", "nvidia-utils" }, { "linux" }, true ) );
      } },
    { "AMD + GTX 1080, chaotic off",
      []
      {
          return DriverPlan::recommend(
              machine( CpuVendor::Amd, { nvidia( kGtx1080 ) } ),
              state( { "nvidia-open", "nvidia-utils", "nvidia-settings" }, { "linux" }, true, false ) );
      } },
    { "AMD + GTX 1080, chaotic on",
      []
      {
          return DriverPlan::recommend(
              machine( CpuVendor::Amd, { nvidia( kGtx1080 ) } ),
              state( { "nvidia-open", "nvidia-utils", "nvidia-settings", "lib32-nvidia-utils", "nvidia-prime" },
                     { "linux", "linux-zen" },
                     true,
                     true ) );
      } },
    { "Kepler GTX 780",
      []
      {
          return DriverPlan::recommend( machine( CpuVendor::Intel, { nvidia( kGtx780 ) } ),
                                        state( { "nvidia-open-dkms", "nvidia-utils" }, { "linux-lts" }, false, true ) );
      } },
    { "Fermi GTX 480",
      []
      {
          return DriverPlan::recommend(
              machine( CpuVendor::Intel, { nvidia( kGtx480 ) } ),
              state( { "nvidia-open", "nvidia-utils", "nvidia-settings", "lib32-nvidia-utils" } ) );
      } },
    { "AMD CPU + GPU, multilib",
      []
      {
          return DriverPlan::recommend( machine( CpuVendor::Amd, { amdGpu( kRx6800 ) } ),
                                        state( { }, { "linux" }, true ) );
      } },
    { "Ivy Bridge + xf86-video-intel",
      []
      {
          return DriverPlan::recommend( machine( CpuVendor::Intel, { intelGpu( kHd4000 ) } ),
                                        state( { "xf86-video-intel", "mesa" } ) );
      } },
    { "Turing, linux + linux-lts",
      []
      {
          return DriverPlan::recommend( machine( CpuVendor::Amd, { nvidia( kRtx2080Ti ) } ),
                                        state( { }, { "linux", "linux-lts" } ) );
      } },
    { "KVM",
      []
      {
          return DriverPlan::recommend(
              machine( CpuVendor::Amd, { gpu( GpuVendor::Other, 0x1af4, 0x1050, true ) }, Virtualization::Kvm ),
              state( { "amd-ucode", "intel-ucode", "nvidia-open", "nvidia-utils", "nvidia-settings" } ) );
      } },
    { "VirtualBox",
      []
      {
          return DriverPlan::recommend( machine( CpuVendor::Intel,
                                                 { gpu( GpuVendor::Other, 0x15ad, 0x0405, true ) },
                                                 Virtualization::VirtualBox ),
                                        state( { "intel-ucode" } ) );
      } },
    { "VMware",
      []
      {
          return DriverPlan::recommend(
              machine( CpuVendor::Intel, { gpu( GpuVendor::Other, 0x15ad, 0x0405, true ) }, Virtualization::VMware ),
              state() );
      } },
    { "Hyper-V",
      []
      {
          return DriverPlan::recommend( machine( CpuVendor::Amd, { }, Virtualization::HyperV ),
                                        state( { }, { }, true, true ) );
      } },
    { "Unknown CPU vendor",
      []
      {
          return DriverPlan::recommend( machine( CpuVendor::Unknown, { } ), state( { "intel-ucode", "amd-ucode" } ) );
      } },
    { "linux-zen and an unknown kernel, Pascal",
      []
      {
          return DriverPlan::recommend(
              machine( CpuVendor::Amd, { nvidia( kGtx1080 ), amdGpu( kRx6800 ) } ),
              state( { "nvidia-580xx-utils" }, { "linux-zen", "linux-custom" }, true, true ) );
      } },
};

}  // namespace

TEST_CASE( "DriverPlan: NVIDIA branches come from NVIDIA's supported-GPU list", "[driverplan]" )
{
    CHECK( DriverPlan::nvidiaBranch( kRtx4060Laptop ) == NvidiaBranch::Current );
    CHECK( DriverPlan::nvidiaBranch( kRtx2080Ti ) == NvidiaBranch::Current );
    CHECK( DriverPlan::nvidiaBranch( 0x1F82 ) == NvidiaBranch::Current );  // GTX 1650 (Turing, TU117)
    CHECK( DriverPlan::nvidiaBranch( kGtx1080 ) == NvidiaBranch::Legacy580 );
    CHECK( DriverPlan::nvidiaBranch( 0x1D81 ) == NvidiaBranch::Legacy580 );  // TITAN V (Volta)
    CHECK( DriverPlan::nvidiaBranch( 0x13C2 ) == NvidiaBranch::Legacy580 );  // GTX 970 (Maxwell)
    CHECK( DriverPlan::nvidiaBranch( kGtx780 ) == NvidiaBranch::Legacy470 );
    CHECK( DriverPlan::nvidiaBranch( kGtx480 ) == NvidiaBranch::Unsupported );
    // Not in the list: newer than the table's driver is assumed current, older is unknown.
    CHECK( DriverPlan::nvidiaBranch( 0x3FFF ) == NvidiaBranch::Current );
    CHECK( DriverPlan::nvidiaBranch( 0x0001 ) == NvidiaBranch::Unknown );
}

TEST_CASE( "DriverPlan: Intel GPU generations", "[driverplan]" )
{
    CHECK( DriverPlan::isPreBroadwellIntel( kHd4000 ) );
    CHECK( DriverPlan::isPreBroadwellIntel( 0x0412 ) );  // Haswell HD 4600
    CHECK( DriverPlan::isPreBroadwellIntel( 0x0F31 ) );  // Bay Trail
    CHECK_FALSE( DriverPlan::isPreBroadwellIntel( 0x1616 ) );  // Broadwell HD 5500
    CHECK_FALSE( DriverPlan::isPreBroadwellIntel( kRaptorLakeIgpu ) );
}

TEST_CASE( "DriverPlan: every plan only names allowlisted packages and services", "[driverplan]" )
{
    for ( const auto& [ name, scenario ] : kScenarios )
    {
        INFO( name );
        requireAllowlisted( scenario() );
    }
}

TEST_CASE( "DriverPlan: candidatePackages is the helper's allowlist", "[driverplan]" )
{
    const auto candidates = DriverPlan::candidatePackages();
    CHECK( candidates.size() == static_cast< qsizetype >( DriverPackages::kPackages.size() ) );
    for ( const auto& p : candidates )
    {
        CHECK( DriverPackages::isDriverPackage( p.toStdString() ) );
    }
    CHECK_FALSE( DriverPackages::isDriverPackage( "linux" ) );
    CHECK_FALSE( DriverPackages::isDriverPackage( "" ) );
    CHECK_FALSE( DriverPackages::isDriverService( "sshd.service" ) );
}

TEST_CASE( "DriverPlan: Intel laptop with an RTX 4060 (hybrid)", "[driverplan]" )
{
    const auto plan = kScenarios[ 0 ].second();
    CHECK( ids( plan )
           == QStringList { "microcode-intel", "remove-microcode-amd", "nvidia", "mesa-intel", "nvidia-prime" } );

    const auto ucode = find( plan, "microcode-intel" ).value();
    CHECK( ucode.alreadySatisfied );
    CHECK_FALSE( ucode.recommended );

    const auto amdUcode = find( plan, "remove-microcode-amd" ).value();
    CHECK( amdUcode.kind == Kind::Remove );
    CHECK( amdUcode.packages == QStringList { "amd-ucode" } );
    CHECK_FALSE( amdUcode.recommended );

    const auto nv = find( plan, "nvidia" ).value();
    CHECK( nv.packages == QStringList { "nvidia-open", "nvidia-utils", "nvidia-settings", "lib32-nvidia-utils" } );
    CHECK( nv.replaces.isEmpty() );
    CHECK( nv.recommended );
    CHECK( nv.needsReboot );
    CHECK_FALSE( nv.needsChaoticAur );
    CHECK_FALSE( nv.alreadySatisfied );

    const auto mesa = find( plan, "mesa-intel" ).value();
    CHECK( mesa.packages
           == QStringList { "mesa", "vulkan-intel", "lib32-mesa", "lib32-vulkan-intel", "intel-media-driver" } );

    const auto prime = find( plan, "nvidia-prime" ).value();
    CHECK( prime.category == DriverPlan::Category::HybridGraphics );
    CHECK( prime.packages == QStringList { "nvidia-prime" } );
    CHECK_FALSE( prime.recommended );
    CHECK( prime.reason.contains( "prime-run" ) );
}

TEST_CASE( "DriverPlan: GTX 1080 needs the 580xx driver from chaotic-aur", "[driverplan]" )
{
    SECTION( "chaotic-aur disabled: shown, not installable" )
    {
        const auto plan = kScenarios[ 1 ].second();
        CHECK( ids( plan ) == QStringList { "microcode-amd", "nvidia-580xx" } );
        const auto nv = find( plan, "nvidia-580xx" ).value();
        CHECK( nv.needsChaoticAur );
        CHECK_FALSE( nv.installable );
        CHECK_FALSE( nv.recommended );
        CHECK( nv.note.contains( "Explorer" ) );
        CHECK( nv.packages
               == QStringList { "nvidia-580xx-dkms",
                                "nvidia-580xx-utils",
                                "nvidia-580xx-settings",
                                "lib32-nvidia-580xx-utils",
                                "linux-headers" } );
        CHECK( nv.replaces == QStringList { "nvidia-open", "nvidia-utils", "nvidia-settings" } );
    }
    SECTION( "chaotic-aur enabled: recommended, headers for every kernel, nvidia-prime reinstalled" )
    {
        const auto plan = kScenarios[ 2 ].second();
        const auto nv = find( plan, "nvidia-580xx" ).value();
        CHECK( nv.installable );
        CHECK( nv.recommended );
        CHECK( nv.note.isEmpty() );
        CHECK( nv.packages.contains( "linux-headers" ) );
        CHECK( nv.packages.contains( "linux-zen-headers" ) );
        // nvidia-prime needs nvidia-utils, so pacman won't remove the old branch without it; it is
        // removed along with it and installed again with the new branch.
        CHECK(
            nv.replaces
            == QStringList { "nvidia-open", "nvidia-utils", "lib32-nvidia-utils", "nvidia-settings", "nvidia-prime" } );
        CHECK( nv.packages.endsWith( "nvidia-prime" ) );
        // No second GPU: no hybrid item.
        CHECK_FALSE( find( plan, "nvidia-prime" ).has_value() );
    }
}

TEST_CASE( "DriverPlan: Kepler GTX 780 gets the 470xx driver", "[driverplan]" )
{
    const auto plan = kScenarios[ 3 ].second();
    const auto nv = find( plan, "nvidia-470xx" ).value();
    CHECK( nv.needsChaoticAur );
    CHECK( nv.installable );
    CHECK( nv.packages
           == QStringList { "nvidia-470xx-dkms", "nvidia-470xx-utils", "nvidia-470xx-settings", "linux-lts-headers" } );
    CHECK( nv.replaces == QStringList { "nvidia-open-dkms", "nvidia-utils" } );
}

TEST_CASE( "DriverPlan: Fermi GTX 480 has no NVIDIA driver; remove it for nouveau", "[driverplan]" )
{
    const auto plan = kScenarios[ 4 ].second();
    CHECK( ids( plan ) == QStringList { "microcode-intel", "remove-nvidia" } );
    const auto rm = find( plan, "remove-nvidia" ).value();
    CHECK( rm.kind == Kind::Remove );
    CHECK( rm.recommended );
    CHECK( rm.packages == QStringList { "nvidia-open", "nvidia-utils", "lib32-nvidia-utils", "nvidia-settings" } );
    CHECK( rm.reason.contains( "nouveau" ) );
}

TEST_CASE( "DriverPlan: AMD CPU and GPU with multilib", "[driverplan]" )
{
    const auto plan = kScenarios[ 5 ].second();
    CHECK( ids( plan ) == QStringList { "microcode-amd", "mesa-amd" } );
    const auto mesa = find( plan, "mesa-amd" ).value();
    CHECK( mesa.packages == QStringList { "mesa", "vulkan-radeon", "lib32-mesa", "lib32-vulkan-radeon" } );
    CHECK( mesa.recommended );
    CHECK_FALSE( mesa.needsReboot );
    CHECK( find( plan, "microcode-amd" ).value().packages == QStringList { "amd-ucode" } );
}

TEST_CASE( "DriverPlan: old Intel HD with xf86-video-intel", "[driverplan]" )
{
    const auto plan = kScenarios[ 6 ].second();
    CHECK( ids( plan ) == QStringList { "microcode-intel", "mesa-intel", "remove-xf86-video-intel" } );
    CHECK( find( plan, "mesa-intel" ).value().packages
           == QStringList { "mesa", "vulkan-intel", "libva-intel-driver" } );
    const auto rm = find( plan, "remove-xf86-video-intel" ).value();
    CHECK( rm.kind == Kind::Remove );
    CHECK_FALSE( rm.recommended );
    CHECK( rm.reason.contains( "modesetting" ) );
}

TEST_CASE( "DriverPlan: Turing with linux and linux-lts uses the prebuilt module for each", "[driverplan]" )
{
    const auto plan = kScenarios[ 7 ].second();
    const auto nv = find( plan, "nvidia" ).value();
    CHECK( nv.packages == QStringList { "nvidia-open", "nvidia-open-lts", "nvidia-utils", "nvidia-settings" } );

    SECTION( "only linux-lts" )
    {
        const auto lts = DriverPlan::recommend( machine( CpuVendor::Amd, { nvidia( kRtx2080Ti ) } ),
                                                state( { }, { "linux-lts" } ) );
        CHECK( find( lts, "nvidia" ).value().packages
               == QStringList { "nvidia-open-lts", "nvidia-utils", "nvidia-settings" } );
    }
    SECTION( "another kernel: DKMS with headers, replacing the prebuilt module" )
    {
        const auto zen = DriverPlan::recommend(
            machine( CpuVendor::Amd, { nvidia( kRtx2080Ti ) } ),
            state( { "nvidia-open", "nvidia-utils", "nvidia-settings" }, { "linux", "linux-zen" } ) );
        const auto item = find( zen, "nvidia" ).value();
        CHECK( item.packages
               == QStringList {
                   "nvidia-open-dkms", "linux-headers", "linux-zen-headers", "nvidia-utils", "nvidia-settings" } );
        CHECK( item.replaces == QStringList { "nvidia-open" } );
        requireAllowlisted( zen );
    }
    SECTION( "nvidia-open-dkms already installed is kept" )
    {
        const auto dkms = DriverPlan::recommend(
            machine( CpuVendor::Amd, { nvidia( kRtx2080Ti ) } ),
            state( { "nvidia-open-dkms", "linux-headers", "nvidia-utils", "nvidia-settings" }, { "linux" } ) );
        CHECK( find( dkms, "nvidia" ).value().alreadySatisfied );
    }
}

TEST_CASE( "DriverPlan: KVM guest", "[driverplan]" )
{
    const auto plan = kScenarios[ 8 ].second();
    CHECK( ids( plan )
           == QStringList { "remove-microcode-intel", "remove-microcode-amd", "remove-nvidia-unused", "vm-kvm" } );
    for ( const auto& id : { "remove-microcode-intel", "remove-microcode-amd", "remove-nvidia-unused" } )
    {
        INFO( id );
        CHECK_FALSE( find( plan, id ).value().recommended );
    }
    const auto vm = find( plan, "vm-kvm" ).value();
    CHECK( vm.packages == QStringList { "qemu-guest-agent", "spice-vdagent" } );
    CHECK( vm.services.isEmpty() );  // udev starts both
    CHECK( vm.recommended );
}

TEST_CASE( "DriverPlan: VirtualBox, VMware and Hyper-V guests", "[driverplan]" )
{
    const auto vbox = kScenarios[ 9 ].second();
    CHECK( ids( vbox ) == QStringList { "remove-microcode-intel", "vm-virtualbox" } );
    CHECK( find( vbox, "vm-virtualbox" ).value().packages == QStringList { "virtualbox-guest-utils" } );
    CHECK( find( vbox, "vm-virtualbox" ).value().services == QStringList { "vboxservice.service" } );

    const auto vmware = kScenarios[ 10 ].second();
    CHECK( ids( vmware ) == QStringList { "vm-vmware" } );
    CHECK( find( vmware, "vm-vmware" ).value().services
           == QStringList { "vmtoolsd.service", "vmware-vmblock-fuse.service" } );

    const auto hyperv = kScenarios[ 11 ].second();
    CHECK( ids( hyperv ) == QStringList { "vm-hyperv" } );
    CHECK( find( hyperv, "vm-hyperv" ).value().services
           == QStringList { "hv_kvp_daemon.service", "hv_vss_daemon.service" } );
}

TEST_CASE( "DriverPlan: a GPU passed through to a VM is treated like real hardware", "[driverplan]" )
{
    const auto plan
        = DriverPlan::recommend( machine( CpuVendor::Amd,
                                          { gpu( GpuVendor::Other, 0x1234, 0x1111, true ), nvidia( kRtx4060Laptop ) },
                                          Virtualization::Kvm ),
                                 state() );
    CHECK( ids( plan ) == QStringList { "nvidia", "vm-kvm" } );
}

TEST_CASE( "DriverPlan: everything already installed", "[driverplan]" )
{
    const auto plan
        = DriverPlan::recommend( machine( CpuVendor::Intel, { intelGpu( kRaptorLakeIgpu ), nvidia( kRtx4060Laptop ) } ),
                                 state( { "intel-ucode",
                                          "nvidia-open",
                                          "nvidia-utils",
                                          "nvidia-settings",
                                          "lib32-nvidia-utils",
                                          "mesa",
                                          "lib32-mesa",
                                          "vulkan-intel",
                                          "lib32-vulkan-intel",
                                          "intel-media-driver",
                                          "nvidia-prime" },
                                        { "linux" },
                                        true ) );
    REQUIRE( plan.items.size() == 4 );
    for ( const auto& item : plan.items )
    {
        INFO( item.id.toStdString() );
        CHECK( item.kind == Kind::Install );
        CHECK( item.alreadySatisfied );
        CHECK_FALSE( item.recommended );
        CHECK( item.installable );
    }
}

TEST_CASE( "DriverPlan: unknown CPU vendor gets no microcode advice", "[driverplan]" )
{
    CHECK( kScenarios[ 12 ].second().items.isEmpty() );
}

TEST_CASE( "DriverPlan: legacy driver with mixed kernels and a second GPU", "[driverplan]" )
{
    const auto plan = kScenarios[ 13 ].second();
    const auto nv = find( plan, "nvidia-580xx" ).value();
    CHECK( nv.packages
           == QStringList { "nvidia-580xx-dkms",
                            "nvidia-580xx-utils",
                            "nvidia-580xx-settings",
                            "lib32-nvidia-580xx-utils",
                            "linux-zen-headers" } );
    CHECK( nv.replaces.isEmpty() );
    CHECK( nv.reason.contains( "linux-custom" ) );
    // AMD + NVIDIA with an installable driver: hybrid.
    CHECK( find( plan, "nvidia-prime" ).has_value() );
}

namespace
{

Item
installItem( QStringList packages, QStringList replaces = { }, QStringList services = { } )
{
    Item item;
    item.kind = Kind::Install;
    item.packages = std::move( packages );
    item.replaces = std::move( replaces );
    item.services = std::move( services );
    return item;
}

Item
removeItem( QStringList packages )
{
    Item item;
    item.kind = Kind::Remove;
    item.packages = std::move( packages );
    return item;
}

}  // namespace

TEST_CASE( "DriverPlan: helperArgs turns checked items into install-drivers options", "[driverplan][helperargs]" )
{
    const QList< Item > items {
        installItem( { "nvidia-580xx-dkms", "nvidia-580xx-utils", "linux-headers" },
                     { "nvidia-open", "nvidia-utils" } ),
        removeItem( { "amd-ucode" } ),
        installItem( { "intel-ucode" } ),
        installItem( { "virtualbox-guest-utils" }, { }, { "vboxservice.service" } ),
    };
    CHECK( DriverPlan::helperArgs( items )
           == QStringList { "install-drivers",
                            "--remove",
                            "nvidia-open",
                            "--remove",
                            "nvidia-utils",
                            "--remove",
                            "amd-ucode",
                            "--install",
                            "nvidia-580xx-dkms",
                            "--install",
                            "nvidia-580xx-utils",
                            "--install",
                            "linux-headers",
                            "--install",
                            "intel-ucode",
                            "--install",
                            "virtualbox-guest-utils",
                            "--enable",
                            "vboxservice.service" } );

    const auto c = DriverPlan::changes( items );
    CHECK( c.remove == QStringList { "nvidia-open", "nvidia-utils", "amd-ucode" } );
    CHECK( c.enable == QStringList { "vboxservice.service" } );
    CHECK( DriverPlan::touchesMicrocode( c ) );
    CHECK_FALSE( DriverPlan::touchesMicrocode( DriverPlan::changes( { installItem( { "mesa" } ) } ) ) );
}

TEST_CASE( "DriverPlan: helperArgs deduplicates", "[driverplan][helperargs]" )
{
    const QList< Item > items {
        installItem( { "mesa", "vulkan-radeon" } ),
        installItem( { "mesa", "vulkan-intel" } ),
        removeItem( { "xf86-video-intel" } ),
        removeItem( { "xf86-video-intel" } ),
    };
    CHECK( DriverPlan::helperArgs( items )
           == QStringList { "install-drivers",
                            "--remove",
                            "xf86-video-intel",
                            "--install",
                            "mesa",
                            "--install",
                            "vulkan-radeon",
                            "--install",
                            "vulkan-intel" } );
}

TEST_CASE( "DriverPlan: helperArgs skips satisfied and uninstallable items", "[driverplan][helperargs]" )
{
    auto satisfied = installItem( { "mesa" }, { }, { "vboxservice.service" } );
    satisfied.alreadySatisfied = true;
    auto blocked = installItem( { "nvidia-580xx-dkms" }, { "nvidia-open" } );
    blocked.installable = false;
    auto satisfiedRemoval = removeItem( { "amd-ucode" } );
    satisfiedRemoval.alreadySatisfied = true;

    CHECK( DriverPlan::helperArgs( { satisfied, blocked, satisfiedRemoval } ).isEmpty() );
    CHECK( DriverPlan::helperArgs( { } ).isEmpty() );
    CHECK( DriverPlan::helperArgs( { satisfied, installItem( { "amd-ucode" } ) } )
           == QStringList { "install-drivers", "--install", "amd-ucode" } );
}

TEST_CASE( "DriverPlan: archer-helper accepts helperArgs for every scenario", "[driverplan][helperargs]" )
{
    for ( const auto& [ name, scenario ] : kScenarios )
    {
        INFO( name );
        const auto plan = scenario();
        const QStringList args = DriverPlan::helperArgs( plan.items );
        if ( args.isEmpty() )
        {
            continue;
        }
        std::vector< std::string > helperArgs;
        for ( const auto& a : args )
        {
            helperArgs.push_back( a.toStdString() );
        }
        const auto parsed = HelperCommands::parseArguments( helperArgs );
        INFO( parsed.error );
        CHECK( parsed.ok );
    }
}
