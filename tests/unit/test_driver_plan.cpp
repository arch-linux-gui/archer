#include "utils/DriverPlan.h"

#include <catch2/catch_test_macros.hpp>

#include <functional>
#include <optional>
#include <utility>
#include <vector>

using namespace HardwareInfo;
using DriverPlan::Category;
using DriverPlan::NvidiaBranch;
using DriverPlan::Option;
using DriverPlan::Plan;

namespace
{

Gpu
gpu( GpuVendor vendor, std::uint16_t vendorId, std::uint16_t deviceId, bool bootVga = false, QString driver = { } )
{
    Gpu g;
    g.vendor = vendor;
    g.vendorId = vendorId;
    g.deviceId = deviceId;
    g.bootVga = bootVga;
    g.kernelDriver = std::move( driver );
    return g;
}

Gpu
nvidia( std::uint16_t deviceId, QString driver = { } )
{
    return gpu( GpuVendor::Nvidia, 0x10de, deviceId, false, std::move( driver ) );
}

Gpu
intelGpu( std::uint16_t deviceId )
{
    return gpu( GpuVendor::Intel, 0x8086, deviceId, true, QStringLiteral( "i915" ) );
}

Gpu
amdGpu( std::uint16_t deviceId, QString driver = QStringLiteral( "amdgpu" ) )
{
    return gpu( GpuVendor::Amd, 0x1002, deviceId, true, std::move( driver ) );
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

std::optional< Option >
find( const Plan& plan, const QString& id )
{
    for ( const auto& option : plan.options )
    {
        if ( option.id == id )
        {
            return option;
        }
    }
    return std::nullopt;
}

QStringList
ids( const Plan& plan )
{
    QStringList out;
    for ( const auto& option : plan.options )
    {
        out << option.id;
    }
    return out;
}

bool
anyContains( const QStringList& texts, const QString& part )
{
    return std::any_of( texts.begin(), texts.end(), [ & ]( const QString& t ) { return t.contains( part ); } );
}

// What holds for every plan: complete options, `missing` and `installed` agree with the system
// state, nothing unavailable unless a reason is given, one GpuStatus per GPU.
void
requireConsistent( const Machine& m, const SystemState& s, const Plan& plan )
{
    CHECK( plan.gpus.size() == m.gpus.size() );
    for ( const auto& option : plan.options )
    {
        INFO( option.id.toStdString() );
        CHECK_FALSE( option.title.isEmpty() );
        CHECK_FALSE( option.description.isEmpty() );
        CHECK_FALSE( option.packages.isEmpty() );
        QStringList unique = option.packages;
        CHECK( unique.removeDuplicates() == 0 );
        CHECK( option.gpuIndex < m.gpus.size() );
        QStringList missing;
        for ( const auto& p : option.packages )
        {
            if ( !s.installedPackages.contains( p ) )
            {
                missing << p;
            }
        }
        CHECK( option.missing == missing );
        CHECK( option.installed == missing.isEmpty() );
        if ( option.installed )
        {
            CHECK( option.available );
        }
        if ( !option.available )
        {
            CHECK_FALSE( option.notes.isEmpty() );
        }
    }
}

// Device IDs, from NVIDIA's supportedchips.html, pci.ids and Linux's i915 pciids.h.
constexpr std::uint16_t kRtx4060Laptop = 0x28E0;  // Ada
constexpr std::uint16_t kRtx3060 = 0x2503;  // Ampere
constexpr std::uint16_t kRtx2080Ti = 0x1E04;  // Turing
constexpr std::uint16_t kGtx1080 = 0x1B80;  // Pascal
constexpr std::uint16_t kGtx780 = 0x1004;  // Kepler
constexpr std::uint16_t kGtx480 = 0x06C0;  // Fermi
constexpr std::uint16_t kRaptorLakeIgpu = 0xA7A0;  // Iris Xe, Raptor Lake-P
constexpr std::uint16_t kHd4000 = 0x0166;  // Ivy Bridge
constexpr std::uint16_t kRx6800 = 0x73BF;

struct Scenario
{
    const char* name;
    Machine machine;
    SystemState state;

    [[nodiscard]] Plan plan() const { return DriverPlan::describe( machine, state ); }
};

const std::vector< Scenario > kScenarios {
    { "Intel laptop + RTX 4060",
      machine( CpuVendor::Intel, { intelGpu( kRaptorLakeIgpu ), nvidia( kRtx4060Laptop, "nouveau" ) } ),
      state( { "amd-ucode", "intel-ucode", "nvidia-open", "nvidia-utils" }, { "linux" }, true ) },
    { "AMD + GTX 1080, chaotic off",
      machine( CpuVendor::Amd, { nvidia( kGtx1080, "nvidia" ) } ),
      state( { "nvidia-open", "nvidia-utils", "nvidia-settings" }, { "linux" }, true, false ) },
    { "AMD + GTX 1080, chaotic on",
      machine( CpuVendor::Amd, { nvidia( kGtx1080 ) } ),
      state( { "nvidia-open", "nvidia-utils", "nvidia-settings", "lib32-nvidia-utils", "nvidia-prime" },
             { "linux", "linux-zen" },
             true,
             true ) },
    { "Kepler GTX 780",
      machine( CpuVendor::Intel, { nvidia( kGtx780 ) } ),
      state( { "nvidia-open-dkms", "nvidia-utils" }, { "linux-lts" }, false, true ) },
    { "Fermi GTX 480",
      machine( CpuVendor::Intel, { nvidia( kGtx480, "nouveau" ) } ),
      state( { "nvidia-open", "nvidia-utils", "nvidia-settings", "lib32-nvidia-utils" } ) },
    { "AMD CPU + GPU, multilib", machine( CpuVendor::Amd, { amdGpu( kRx6800 ) } ), state( { }, { "linux" }, true ) },
    { "Ivy Bridge + xf86-video-intel",
      machine( CpuVendor::Intel, { intelGpu( kHd4000 ) } ),
      state( { "xf86-video-intel", "mesa" } ) },
    { "Turing, linux + linux-lts",
      machine( CpuVendor::Amd, { nvidia( kRtx2080Ti ) } ),
      state( { }, { "linux", "linux-lts" } ) },
    { "KVM",
      machine( CpuVendor::Amd, { gpu( GpuVendor::Other, 0x1af4, 0x1050, true, "virtio-pci" ) }, Virtualization::Kvm ),
      state( { "amd-ucode", "intel-ucode", "nvidia-open", "nvidia-utils", "nvidia-settings" } ) },
    { "VirtualBox",
      machine( CpuVendor::Intel, { gpu( GpuVendor::Other, 0x15ad, 0x0405, true ) }, Virtualization::VirtualBox ),
      state( { "intel-ucode" } ) },
    { "VMware",
      machine( CpuVendor::Intel, { gpu( GpuVendor::Other, 0x15ad, 0x0405, true ) }, Virtualization::VMware ),
      state() },
    { "Hyper-V", machine( CpuVendor::Amd, { }, Virtualization::HyperV ), state( { }, { }, true, true ) },
    { "Unknown CPU vendor", machine( CpuVendor::Unknown, { } ), state( { "intel-ucode", "amd-ucode" } ) },
    { "linux-zen and an unknown kernel, Pascal",
      machine( CpuVendor::Amd, { nvidia( kGtx1080 ), amdGpu( kRx6800 ) } ),
      state( { "nvidia-580xx-utils" }, { "linux-zen", "linux-custom" }, true, true ) },
    { "Intel laptop + RTX 3060 on nouveau, nvidia-open installed",
      machine( CpuVendor::Intel, { intelGpu( kRaptorLakeIgpu ), nvidia( kRtx3060, "nouveau" ) } ),
      state( { "intel-ucode",
               "mesa",
               "vulkan-intel",
               "nvidia-open",
               "nvidia-utils",
               "nvidia-settings",
               "lib32-nvidia-utils" },
             { "linux" },
             true,
             true ) },
};

}  // namespace

TEST_CASE( "DriverPlan: NVIDIA branches come from NVIDIA's supported-GPU list", "[driverplan]" )
{
    CHECK( DriverPlan::nvidiaBranch( kRtx4060Laptop ) == NvidiaBranch::Current );
    CHECK( DriverPlan::nvidiaBranch( kRtx3060 ) == NvidiaBranch::Current );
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

TEST_CASE( "DriverPlan: kernel drivers are described plainly", "[driverplan]" )
{
    CHECK( DriverPlan::describeKernelDriver( "nvidia" ) == "nvidia (NVIDIA's driver)" );
    CHECK( DriverPlan::describeKernelDriver( "nouveau" ) == "nouveau (open-source driver)" );
    CHECK( DriverPlan::describeKernelDriver( "amdgpu" ) == "amdgpu (open-source driver)" );
    CHECK( DriverPlan::describeKernelDriver( "radeon" ) == "radeon (open-source driver for older AMD cards)" );
    CHECK( DriverPlan::describeKernelDriver( "i915" ) == "i915 (open-source driver)" );
    CHECK( DriverPlan::describeKernelDriver( "xe" ) == "xe (open-source driver)" );
    CHECK( DriverPlan::describeKernelDriver( "" ) == "No driver loaded" );
    CHECK( DriverPlan::describeKernelDriver( "virtio-pci" ) == "virtio-pci" );
}

TEST_CASE( "DriverPlan: every plan is consistent, and only ever installs", "[driverplan]" )
{
    for ( const auto& scenario : kScenarios )
    {
        INFO( scenario.name );
        requireConsistent( scenario.machine, scenario.state, scenario.plan() );
    }
}

TEST_CASE( "DriverPlan: Intel laptop with an RTX 4060 (hybrid)", "[driverplan]" )
{
    const auto plan = kScenarios[ 0 ].plan();
    // No "remove amd-ucode": the other vendor's microcode is left alone.
    CHECK( ids( plan ) == QStringList { "microcode-intel", "nvidia", "vulkan-intel", "video-intel", "nvidia-prime" } );

    const auto ucode = find( plan, "microcode-intel" ).value();
    CHECK( ucode.installed );
    CHECK( ucode.category == Category::Microcode );
    CHECK( plan.microcodeNote.isEmpty() );

    const auto nv = find( plan, "nvidia" ).value();
    CHECK( nv.gpuIndex == 1 );
    CHECK( nv.packages == QStringList { "nvidia-open", "nvidia-utils", "nvidia-settings", "lib32-nvidia-utils" } );
    CHECK( nv.missing == QStringList { "nvidia-settings", "lib32-nvidia-utils" } );
    CHECK_FALSE( nv.installed );
    CHECK( nv.available );
    CHECK( nv.needsRestart );
    CHECK_FALSE( nv.needsChaoticAur );

    const auto vulkan = find( plan, "vulkan-intel" ).value();
    CHECK( vulkan.gpuIndex == 0 );
    CHECK( vulkan.packages == QStringList { "vulkan-intel", "lib32-vulkan-intel" } );
    CHECK( vulkan.description.contains( "Proton" ) );
    CHECK( find( plan, "video-intel" ).value().packages == QStringList { "intel-media-driver" } );

    const auto prime = find( plan, "nvidia-prime" ).value();
    CHECK( prime.category == Category::HybridGraphics );
    CHECK( prime.gpuIndex == -1 );
    CHECK( prime.packages == QStringList { "nvidia-prime" } );
    CHECK( prime.available );
    CHECK( prime.description.contains( "prime-run" ) );
    CHECK( anyContains( prime.notes, "together with the NVIDIA driver" ) );

    REQUIRE( plan.gpus.size() == 2 );
    CHECK( plan.gpus[ 0 ].driverInUse == "i915 (open-source driver)" );
    CHECK( anyContains( plan.gpus[ 0 ].notes, "Mesa is not installed" ) );
    CHECK( plan.gpus[ 1 ].driverInUse == "nouveau (open-source driver)" );
    CHECK( plan.gpus[ 1 ].nvidiaBranch == NvidiaBranch::Current );
    CHECK( plan.gpus[ 1 ].installedPackages == QStringList { "nvidia-open", "nvidia-utils" } );
    CHECK( anyContains( plan.gpus[ 1 ].notes, "but not in use" ) );
    CHECK( anyContains( plan.gpus[ 1 ].notes, "boot menu" ) );
    CHECK( plan.graphicsNotes.isEmpty() );
}

TEST_CASE( "DriverPlan: RTX 3060 on nouveau with nvidia-open installed", "[driverplan]" )
{
    const auto plan = kScenarios[ 14 ].plan();
    const auto nv = find( plan, "nvidia" ).value();
    CHECK( nv.installed );
    CHECK( nv.missing.isEmpty() );
    CHECK( find( plan, "vulkan-intel" ).value().missing == QStringList { "lib32-vulkan-intel" } );
    CHECK( anyContains( plan.gpus[ 0 ].notes, "Mesa provides OpenGL" ) );
    CHECK( plan.gpus[ 0 ].installedPackages == QStringList { "mesa" } );
    CHECK( plan.gpus[ 1 ].installedPackages
           == QStringList { "nvidia-open", "nvidia-utils", "lib32-nvidia-utils", "nvidia-settings" } );
    CHECK( anyContains( plan.gpus[ 1 ].notes, "The NVIDIA driver is installed but not in use" ) );
    // The driver is installed, so nvidia-prime needs nothing else.
    const auto prime = find( plan, "nvidia-prime" ).value();
    CHECK( prime.notes.isEmpty() );
    CHECK( prime.available );
}

TEST_CASE( "DriverPlan: the NVIDIA driver in use", "[driverplan]" )
{
    const auto plan = DriverPlan::describe( machine( CpuVendor::Amd, { nvidia( kRtx2080Ti, "nvidia" ) } ),
                                            state( { "nvidia-open", "nvidia-utils", "nvidia-settings" } ) );
    CHECK( plan.gpus[ 0 ].driverInUse == "nvidia (NVIDIA's driver)" );
    CHECK( plan.gpus[ 0 ].notes == QStringList { "The NVIDIA driver is installed and in use." } );
    CHECK( find( plan, "nvidia" ).value().installed );

    const auto none = DriverPlan::describe( machine( CpuVendor::Amd, { nvidia( kRtx2080Ti, "nouveau" ) } ), state() );
    CHECK( none.gpus[ 0 ].installedPackages.isEmpty() );
    CHECK( anyContains( none.gpus[ 0 ].notes, "No NVIDIA driver is installed" ) );
}

TEST_CASE( "DriverPlan: GTX 1080 needs the 580xx driver from chaotic-aur", "[driverplan]" )
{
    SECTION( "chaotic-aur disabled: shown, not available" )
    {
        const auto plan = kScenarios[ 1 ].plan();
        CHECK( ids( plan ) == QStringList { "microcode-amd", "nvidia-580xx" } );
        const auto nv = find( plan, "nvidia-580xx" ).value();
        CHECK( nv.needsChaoticAur );
        CHECK_FALSE( nv.available );
        CHECK_FALSE( nv.installed );
        CHECK( anyContains( nv.notes, "Needs the Chaotic-AUR repository" ) );
        CHECK( nv.packages
               == QStringList { "nvidia-580xx-dkms",
                                "nvidia-580xx-utils",
                                "nvidia-580xx-settings",
                                "lib32-nvidia-580xx-utils",
                                "linux-headers" } );
        // The installed current driver doesn't drive Pascal: said, but nothing is removed.
        CHECK( plan.gpus[ 0 ].nvidiaBranch == NvidiaBranch::Legacy580 );
        CHECK( anyContains( plan.gpus[ 0 ].notes, "does not support this card; the NVIDIA 580 legacy driver does" ) );
    }
    SECTION( "chaotic-aur enabled: available, headers for every kernel" )
    {
        const auto plan = kScenarios[ 2 ].plan();
        const auto nv = find( plan, "nvidia-580xx" ).value();
        CHECK( nv.available );
        CHECK( nv.notes == QStringList { "From the Chaotic-AUR repository." } );
        CHECK( nv.packages.contains( "linux-headers" ) );
        CHECK( nv.packages.contains( "linux-zen-headers" ) );
        CHECK_FALSE( nv.packages.contains( "nvidia-prime" ) );
        // No second GPU: no hybrid option.
        CHECK_FALSE( find( plan, "nvidia-prime" ).has_value() );
    }
    SECTION( "hybrid with chaotic-aur disabled: nvidia-prime waits for the driver" )
    {
        const auto plan
            = DriverPlan::describe( machine( CpuVendor::Intel, { intelGpu( kRaptorLakeIgpu ), nvidia( kGtx1080 ) } ),
                                    state( { }, { "linux" }, false, false ) );
        const auto prime = find( plan, "nvidia-prime" ).value();
        CHECK_FALSE( prime.available );
        CHECK_FALSE( prime.needsChaoticAur );
        CHECK( anyContains( prime.notes, "together with the NVIDIA driver" ) );
    }
}

TEST_CASE( "DriverPlan: Kepler GTX 780 gets the 470xx driver", "[driverplan]" )
{
    const auto plan = kScenarios[ 3 ].plan();
    const auto nv = find( plan, "nvidia-470xx" ).value();
    CHECK( nv.needsChaoticAur );
    CHECK( nv.available );
    CHECK( nv.packages
           == QStringList { "nvidia-470xx-dkms", "nvidia-470xx-utils", "nvidia-470xx-settings", "linux-lts-headers" } );
    CHECK( nv.description.contains( "X11" ) );
    CHECK( anyContains( plan.gpus[ 0 ].notes, "does not support this card; the NVIDIA 470 legacy driver does" ) );
}

TEST_CASE( "DriverPlan: Fermi GTX 480 has no NVIDIA driver; nouveau is the one to use", "[driverplan]" )
{
    const auto plan = kScenarios[ 4 ].plan();
    CHECK( ids( plan ) == QStringList { "microcode-intel" } );
    const auto& status = plan.gpus[ 0 ];
    CHECK( status.nvidiaBranch == NvidiaBranch::Unsupported );
    CHECK( anyContains( status.notes, "No NVIDIA driver supports this card" ) );
    CHECK( anyContains( status.notes, "nouveau" ) );
    CHECK( anyContains( status.notes, "The installed NVIDIA packages don't support it." ) );
    CHECK( status.installedPackages
           == QStringList { "nvidia-open", "nvidia-utils", "lib32-nvidia-utils", "nvidia-settings" } );

    SECTION( "an NVIDIA card not in NVIDIA's list gets no driver option either" )
    {
        const auto unknown = DriverPlan::describe( machine( CpuVendor::Intel, { nvidia( 0x0001 ) } ), state() );
        CHECK( ids( unknown ) == QStringList { "microcode-intel" } );
        CHECK( anyContains( unknown.gpus[ 0 ].notes, "not in NVIDIA's list" ) );
    }
}

TEST_CASE( "DriverPlan: AMD CPU and GPU with multilib", "[driverplan]" )
{
    const auto plan = kScenarios[ 5 ].plan();
    CHECK( ids( plan ) == QStringList { "microcode-amd", "vulkan-amd" } );
    const auto vulkan = find( plan, "vulkan-amd" ).value();
    CHECK( vulkan.packages == QStringList { "vulkan-radeon", "lib32-vulkan-radeon" } );
    CHECK( vulkan.gpuIndex == 0 );
    CHECK_FALSE( vulkan.needsRestart );
    CHECK( vulkan.notes.isEmpty() );
    CHECK( find( plan, "microcode-amd" ).value().packages == QStringList { "amd-ucode" } );
    CHECK( plan.gpus[ 0 ].driverInUse == "amdgpu (open-source driver)" );

    SECTION( "a card on the radeon driver: Vulkan needs amdgpu" )
    {
        const auto radeon = DriverPlan::describe( machine( CpuVendor::Amd, { amdGpu( 0x6798, "radeon" ) } ), state() );
        const auto option = find( radeon, "vulkan-amd" ).value();
        CHECK( option.packages == QStringList { "vulkan-radeon" } );
        CHECK( anyContains( option.notes, "amdgpu" ) );
    }
}

TEST_CASE( "DriverPlan: old Intel HD with xf86-video-intel", "[driverplan]" )
{
    const auto plan = kScenarios[ 6 ].plan();
    // xf86-video-intel is left alone: nothing is ever offered for removal.
    CHECK( ids( plan ) == QStringList { "microcode-intel", "vulkan-intel", "video-intel" } );
    CHECK( find( plan, "video-intel" ).value().packages == QStringList { "libva-intel-driver" } );
    CHECK( find( plan, "vulkan-intel" ).value().packages == QStringList { "vulkan-intel" } );
    CHECK( plan.gpus[ 0 ].installedPackages == QStringList { "mesa" } );

    SECTION( "old and new Intel GPUs together need both VA-API drivers" )
    {
        const auto both = DriverPlan::describe(
            machine( CpuVendor::Intel, { intelGpu( kHd4000 ), intelGpu( kRaptorLakeIgpu ) } ), state() );
        CHECK( find( both, "video-intel" ).value().packages
               == QStringList { "intel-media-driver", "libva-intel-driver" } );
        CHECK( ids( both ) == QStringList { "microcode-intel", "vulkan-intel", "video-intel" } );
    }
}

TEST_CASE( "DriverPlan: Turing with linux and linux-lts uses the prebuilt module for each", "[driverplan]" )
{
    const auto plan = kScenarios[ 7 ].plan();
    const auto nv = find( plan, "nvidia" ).value();
    CHECK( nv.packages == QStringList { "nvidia-open", "nvidia-open-lts", "nvidia-utils", "nvidia-settings" } );

    SECTION( "only linux-lts" )
    {
        const auto lts = DriverPlan::describe( machine( CpuVendor::Amd, { nvidia( kRtx2080Ti ) } ),
                                               state( { }, { "linux-lts" } ) );
        CHECK( find( lts, "nvidia" ).value().packages
               == QStringList { "nvidia-open-lts", "nvidia-utils", "nvidia-settings" } );
    }
    SECTION( "another kernel: DKMS with headers" )
    {
        const auto zen = DriverPlan::describe(
            machine( CpuVendor::Amd, { nvidia( kRtx2080Ti ) } ),
            state( { "nvidia-open", "nvidia-utils", "nvidia-settings" }, { "linux", "linux-zen" } ) );
        const auto option = find( zen, "nvidia" ).value();
        CHECK( option.packages
               == QStringList {
                   "nvidia-open-dkms", "linux-headers", "linux-zen-headers", "nvidia-utils", "nvidia-settings" } );
        CHECK( option.missing == QStringList { "nvidia-open-dkms", "linux-headers", "linux-zen-headers" } );
    }
    SECTION( "nvidia-open-dkms already installed is kept" )
    {
        const auto dkms = DriverPlan::describe(
            machine( CpuVendor::Amd, { nvidia( kRtx2080Ti ) } ),
            state( { "nvidia-open-dkms", "linux-headers", "nvidia-utils", "nvidia-settings" }, { "linux" } ) );
        CHECK( find( dkms, "nvidia" ).value().installed );
    }
}

TEST_CASE( "DriverPlan: KVM guest", "[driverplan]" )
{
    const auto plan = kScenarios[ 8 ].plan();
    CHECK( ids( plan ) == QStringList { "microcode-amd", "vm-kvm" } );
    // In a VM the microcode is still shown (and installable), with a note that it isn't loaded.
    CHECK( find( plan, "microcode-amd" ).value().installed );
    CHECK( plan.microcodeNote.contains( "Virtual machines don't load microcode" ) );
    // NVIDIA packages but no NVIDIA card: said, not removed.
    REQUIRE( plan.graphicsNotes.size() == 1 );
    CHECK( plan.graphicsNotes[ 0 ].contains( "nvidia-open, nvidia-utils, nvidia-settings" ) );
    CHECK( plan.graphicsNotes[ 0 ].contains( "no NVIDIA graphics card" ) );
    CHECK( plan.gpus[ 0 ].driverInUse == "virtio-pci" );
    CHECK( plan.gpus[ 0 ].notes.isEmpty() );

    const auto vm = find( plan, "vm-kvm" ).value();
    CHECK( vm.category == Category::VirtualMachine );
    CHECK( vm.packages == QStringList { "qemu-guest-agent", "spice-vdagent" } );
    CHECK( vm.notes.isEmpty() );  // udev starts both

    SECTION( "missing microcode in a VM can still be installed" )
    {
        const auto bare = DriverPlan::describe( machine( CpuVendor::Intel, { }, Virtualization::Kvm ), state() );
        const auto ucode = find( bare, "microcode-intel" ).value();
        CHECK_FALSE( ucode.installed );
        CHECK( ucode.available );
        CHECK_FALSE( bare.microcodeNote.isEmpty() );
    }
}

TEST_CASE( "DriverPlan: VirtualBox, VMware and Hyper-V guests", "[driverplan]" )
{
    const auto vbox = kScenarios[ 9 ].plan();
    CHECK( ids( vbox ) == QStringList { "microcode-intel", "vm-virtualbox" } );
    CHECK( find( vbox, "vm-virtualbox" ).value().packages == QStringList { "virtualbox-guest-utils" } );
    CHECK( anyContains( find( vbox, "vm-virtualbox" ).value().notes, "systemctl enable --now vboxservice.service" ) );

    const auto vmware = kScenarios[ 10 ].plan();
    CHECK( ids( vmware ) == QStringList { "microcode-intel", "vm-vmware" } );
    CHECK( anyContains( find( vmware, "vm-vmware" ).value().notes, "vmtoolsd.service vmware-vmblock-fuse.service" ) );

    const auto hyperv = kScenarios[ 11 ].plan();
    CHECK( ids( hyperv ) == QStringList { "microcode-amd", "vm-hyperv" } );
    CHECK( anyContains( find( hyperv, "vm-hyperv" ).value().notes, "hv_kvp_daemon.service hv_vss_daemon.service" ) );
    CHECK( hyperv.gpus.isEmpty() );
}

TEST_CASE( "DriverPlan: a GPU passed through to a VM is treated like real hardware", "[driverplan]" )
{
    const auto plan
        = DriverPlan::describe( machine( CpuVendor::Amd,
                                         { gpu( GpuVendor::Other, 0x1234, 0x1111, true ), nvidia( kRtx4060Laptop ) },
                                         Virtualization::Kvm ),
                                state() );
    CHECK( ids( plan ) == QStringList { "microcode-amd", "nvidia", "vm-kvm" } );
    CHECK( find( plan, "nvidia" ).value().gpuIndex == 1 );
}

TEST_CASE( "DriverPlan: everything already installed", "[driverplan]" )
{
    const auto plan
        = DriverPlan::describe( machine( CpuVendor::Intel, { intelGpu( kRaptorLakeIgpu ), nvidia( kRtx4060Laptop ) } ),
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
    REQUIRE( plan.options.size() == 5 );
    for ( const auto& option : plan.options )
    {
        INFO( option.id.toStdString() );
        CHECK( option.installed );
        CHECK( option.available );
        CHECK( option.missing.isEmpty() );
    }
    CHECK( DriverPlan::packagesToInstall( plan.options ).isEmpty() );
}

TEST_CASE( "DriverPlan: unknown CPU vendor gets a note and no microcode option", "[driverplan]" )
{
    const auto plan = kScenarios[ 12 ].plan();
    CHECK( plan.options.isEmpty() );
    CHECK( plan.microcodeNote == "Unknown processor vendor" );
}

TEST_CASE( "DriverPlan: legacy driver with mixed kernels and a second GPU", "[driverplan]" )
{
    const auto plan = kScenarios[ 13 ].plan();
    const auto nv = find( plan, "nvidia-580xx" ).value();
    CHECK( nv.gpuIndex == 0 );
    CHECK( nv.packages
           == QStringList { "nvidia-580xx-dkms",
                            "nvidia-580xx-utils",
                            "nvidia-580xx-settings",
                            "lib32-nvidia-580xx-utils",
                            "linux-zen-headers" } );
    CHECK( anyContains( nv.notes, "linux-custom" ) );
    CHECK( find( plan, "vulkan-amd" ).value().gpuIndex == 1 );
    // AMD + NVIDIA with a supported driver: hybrid.
    CHECK( find( plan, "nvidia-prime" ).has_value() );
    // The 580 utils are the right branch: installed, not in use.
    CHECK( anyContains( plan.gpus[ 0 ].notes, "but not in use" ) );
}

namespace
{

Option
option( QStringList packages, QStringList missing, bool available = true )
{
    Option o;
    o.packages = std::move( packages );
    o.missing = std::move( missing );
    o.installed = o.missing.isEmpty();
    o.available = available;
    return o;
}

}  // namespace

TEST_CASE( "DriverPlan: packagesToInstall takes the missing packages, deduplicated, in order",
           "[driverplan][explorer]" )
{
    const QList< Option > chosen {
        option( { "nvidia-open", "nvidia-utils", "nvidia-settings" }, { "nvidia-utils", "nvidia-settings" } ),
        option( { "nvidia-prime" }, { "nvidia-prime" } ),
        option( { "vulkan-intel", "nvidia-settings" }, { "vulkan-intel", "nvidia-settings" } ),
        option( { "intel-ucode" }, { } ),
        option( { "nvidia-580xx-dkms" }, { "nvidia-580xx-dkms" }, false ),
    };
    CHECK( DriverPlan::packagesToInstall( chosen )
           == QStringList { "nvidia-utils", "nvidia-settings", "nvidia-prime", "vulkan-intel" } );
    CHECK( DriverPlan::packagesToInstall( { } ).isEmpty() );
}

TEST_CASE( "DriverPlan: Explorer's command line", "[driverplan][explorer]" )
{
    CHECK(
        DriverPlan::explorerInstallArguments( { "nvidia-open", "nvidia-utils", "nvidia-open", "lib32-nvidia-utils" } )
        == QStringList { "--install", "nvidia-open", "nvidia-utils", "lib32-nvidia-utils" } );
    CHECK( DriverPlan::explorerInstallArguments( { } ).isEmpty() );
    // Package names only: nothing empty or option-like reaches Explorer.
    CHECK( DriverPlan::explorerInstallArguments( { "", "--settings", "-Rns", "mesa" } )
           == QStringList { "--install", "mesa" } );
    CHECK( DriverPlan::explorerInstallArguments( { "--settings" } ).isEmpty() );
    CHECK( DriverPlan::explorerSettingsArguments() == QStringList { "--settings" } );

    for ( const auto& scenario : kScenarios )
    {
        INFO( scenario.name );
        const auto plan = scenario.plan();
        const QStringList packages = DriverPlan::packagesToInstall( plan.options );
        const QStringList args = DriverPlan::explorerInstallArguments( packages );
        if ( packages.isEmpty() )
        {
            CHECK( args.isEmpty() );
            continue;
        }
        CHECK( args.first() == "--install" );
        CHECK( args.mid( 1 ) == packages );
    }
}
