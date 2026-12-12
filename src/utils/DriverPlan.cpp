#include "DriverPlan.h"

#include <QCoreApplication>

#include <algorithm>
#include <array>
#include <iterator>
#include <optional>

namespace DriverPlan
{

namespace
{

using HardwareInfo::CpuVendor;
using HardwareInfo::Gpu;
using HardwareInfo::GpuVendor;
using HardwareInfo::Machine;
using HardwareInfo::SystemState;
using HardwareInfo::Virtualization;

struct NvidiaRange
{
    std::uint16_t first;
    std::uint16_t last;
    NvidiaBranch branch;
};

// clang-format off
constexpr NvidiaRange kNvidiaRanges[] = {
#include "NvidiaGenerations.inc"
};
// clang-format on

constexpr bool
nvidiaRangesSorted()
{
    for ( std::size_t i = 0; i < std::size( kNvidiaRanges ); ++i )
    {
        if ( kNvidiaRanges[ i ].first > kNvidiaRanges[ i ].last )
        {
            return false;
        }
        if ( i > 0 && kNvidiaRanges[ i - 1 ].last >= kNvidiaRanges[ i ].first )
        {
            return false;
        }
    }
    return true;
}
static_assert( nvidiaRangesSorted(), "NvidiaGenerations.inc must be sorted and non-overlapping" );

// The highest device ID NVIDIA lists under a legacy branch. An ID above it that the table
// doesn't know is a GPU newer than the driver the table came from, so the current driver.
constexpr std::uint16_t
lastLegacyDeviceId()
{
    std::uint16_t last = 0;
    for ( const auto& r : kNvidiaRanges )
    {
        if ( r.branch != NvidiaBranch::Current )
        {
            last = std::max( last, r.last );
        }
    }
    return last;
}

// Intel GPUs before Broadwell: the IDs of INTEL_I810_IDS through INTEL_VLV_IDS (i810 up to
// Haswell and Valleyview/Bay Trail) in Linux 7.3's include/drm/intel/pciids.h. Everything
// from INTEL_BDW_IDS on is Broadwell or newer. Sorted for binary search.
constexpr std::array< std::uint16_t, 112 > kPreBroadwellIntel {
    0x0042, 0x0046, 0x0102, 0x0106, 0x010A, 0x0112, 0x0116, 0x0122, 0x0126, 0x0152, 0x0156, 0x015A, 0x0162, 0x0166,
    0x016A, 0x0402, 0x0406, 0x040A, 0x040B, 0x040E, 0x0412, 0x0416, 0x041A, 0x041B, 0x041E, 0x0422, 0x0426, 0x042A,
    0x042B, 0x042E, 0x0A02, 0x0A06, 0x0A0A, 0x0A0B, 0x0A0E, 0x0A12, 0x0A16, 0x0A1A, 0x0A1B, 0x0A1E, 0x0A22, 0x0A26,
    0x0A2A, 0x0A2B, 0x0A2E, 0x0C02, 0x0C06, 0x0C0A, 0x0C0B, 0x0C0E, 0x0C12, 0x0C16, 0x0C1A, 0x0C1B, 0x0C1E, 0x0C22,
    0x0C26, 0x0C2A, 0x0C2B, 0x0C2E, 0x0D02, 0x0D06, 0x0D0A, 0x0D0B, 0x0D0E, 0x0D12, 0x0D16, 0x0D1A, 0x0D1B, 0x0D1E,
    0x0D22, 0x0D26, 0x0D2A, 0x0D2B, 0x0D2E, 0x0F30, 0x0F31, 0x0F32, 0x0F33, 0x1132, 0x2562, 0x2572, 0x2582, 0x258A,
    0x2592, 0x2772, 0x27A2, 0x27AE, 0x2972, 0x2982, 0x2992, 0x29A2, 0x29B2, 0x29C2, 0x29D2, 0x2A02, 0x2A12, 0x2A42,
    0x2E02, 0x2E12, 0x2E22, 0x2E32, 0x2E42, 0x2E92, 0x3577, 0x3582, 0x358E, 0x7121, 0x7123, 0x7125, 0xA001, 0xA011
};
static_assert( std::is_sorted( kPreBroadwellIntel.begin(), kPreBroadwellIntel.end() ) );

// Every NVIDIA driver package of every branch, except nvidia-prime (which works with any of them).
const QStringList kNvidiaDriverPackages {
    QStringLiteral( "nvidia-open" ),
    QStringLiteral( "nvidia-open-lts" ),
    QStringLiteral( "nvidia-open-dkms" ),
    QStringLiteral( "nvidia-utils" ),
    QStringLiteral( "lib32-nvidia-utils" ),
    QStringLiteral( "nvidia-settings" ),
    QStringLiteral( "nvidia-580xx-dkms" ),
    QStringLiteral( "nvidia-580xx-utils" ),
    QStringLiteral( "lib32-nvidia-580xx-utils" ),
    QStringLiteral( "nvidia-580xx-settings" ),
    QStringLiteral( "nvidia-470xx-dkms" ),
    QStringLiteral( "nvidia-470xx-utils" ),
    QStringLiteral( "lib32-nvidia-470xx-utils" ),
    QStringLiteral( "nvidia-470xx-settings" ),
};

// Arch's official kernels, whose headers package is "<kernel>-headers". DKMS modules are built
// for other kernels only if the user installs their headers.
const QStringList kKnownKernels {
    QStringLiteral( "linux" ),          QStringLiteral( "linux-lts" ), QStringLiteral( "linux-zen" ),
    QStringLiteral( "linux-hardened" ), QStringLiteral( "linux-rt" ),  QStringLiteral( "linux-rt-lts" ),
};

QString
tr( const char* text )
{
    return QCoreApplication::translate( "DriverPlan", text );
}

QString
joined( const QStringList& names )
{
    return names.join( QStringLiteral( ", " ) );
}

// The driver branch the installed NVIDIA packages belong to, judged by the kernel module (or, with
// none, the utils package); Unknown if no NVIDIA driver is installed.
NvidiaBranch
installedNvidiaBranch( const QStringList& installed )
{
    const auto has = [ & ]( const char* name ) { return installed.contains( QLatin1String( name ) ); };
    if ( has( "nvidia-open" ) || has( "nvidia-open-lts" ) || has( "nvidia-open-dkms" ) )
    {
        return NvidiaBranch::Current;
    }
    if ( has( "nvidia-580xx-dkms" ) )
    {
        return NvidiaBranch::Legacy580;
    }
    if ( has( "nvidia-470xx-dkms" ) )
    {
        return NvidiaBranch::Legacy470;
    }
    if ( has( "nvidia-utils" ) )
    {
        return NvidiaBranch::Current;
    }
    if ( has( "nvidia-580xx-utils" ) )
    {
        return NvidiaBranch::Legacy580;
    }
    if ( has( "nvidia-470xx-utils" ) )
    {
        return NvidiaBranch::Legacy470;
    }
    return NvidiaBranch::Unknown;
}

QString
nvidiaDriverName( NvidiaBranch branch )
{
    switch ( branch )
    {
    case NvidiaBranch::Current:
        return tr( "the current NVIDIA driver" );
    case NvidiaBranch::Legacy580:
        return tr( "the NVIDIA 580 legacy driver" );
    case NvidiaBranch::Legacy470:
        return tr( "the NVIDIA 470 legacy driver" );
    case NvidiaBranch::Unknown:
    case NvidiaBranch::Unsupported:
        break;
    }
    return { };
}

bool
isSupportedBranch( NvidiaBranch branch )
{
    return branch == NvidiaBranch::Current || branch == NvidiaBranch::Legacy580 || branch == NvidiaBranch::Legacy470;
}

class Builder
{
public:
    Builder( const Machine& m, const SystemState& s )
        : machine( m )
        , state( s )
    {
    }

    Plan build()
    {
        microcode();
        graphics();
        virtualMachine();
        return plan;
    }

private:
    const Machine& machine;
    const SystemState& state;
    Plan plan;

    bool installed( const QString& package ) const { return state.installedPackages.contains( package ); }

    QStringList installedOf( const QStringList& packages ) const
    {
        QStringList out;
        for ( const auto& p : packages )
        {
            if ( installed( p ) )
            {
                out << p;
            }
        }
        return out;
    }

    QStringList kernels() const
    {
        // No kernel found means detection failed; ALG installs `linux`.
        return state.kernels.isEmpty() ? QStringList { QStringLiteral( "linux" ) } : state.kernels;
    }

    qsizetype firstGpu( GpuVendor vendor ) const
    {
        for ( qsizetype i = 0; i < machine.gpus.size(); ++i )
        {
            if ( machine.gpus.at( i ).vendor == vendor )
            {
                return i;
            }
        }
        return -1;
    }

    bool hasGpu( GpuVendor vendor ) const { return firstGpu( vendor ) >= 0; }

    // Fills in the derived fields and adds the option.
    const Option& add( Option option )
    {
        for ( const auto& p : option.packages )
        {
            if ( !installed( p ) )
            {
                option.missing << p;
            }
        }
        option.installed = option.missing.isEmpty();
        if ( option.installed )
        {
            option.available = true;
        }
        else if ( option.needsChaoticAur )
        {
            option.available = state.chaoticAurEnabled;
            option.notes.prepend( state.chaoticAurEnabled
                                      ? tr( "From the Chaotic-AUR repository." )
                                      : tr( "Needs the Chaotic-AUR repository, which is not enabled." ) );
        }
        plan.options.append( option );
        return plan.options.last();
    }

    void microcode()
    {
        const auto vendor = machine.cpu.vendor;
        if ( vendor == CpuVendor::Unknown )
        {
            plan.microcodeNote = tr( "Unknown processor vendor" );
            return;
        }
        if ( machine.virtualization != Virtualization::None )
        {
            plan.microcodeNote
                = tr( "Virtual machines don't load microcode: the host computer updates the processor's microcode." );
        }

        const bool isIntel = vendor == CpuVendor::Intel;
        Option option;
        option.id = isIntel ? QStringLiteral( "microcode-intel" ) : QStringLiteral( "microcode-amd" );
        option.category = Category::Microcode;
        option.packages = { isIntel ? QStringLiteral( "intel-ucode" ) : QStringLiteral( "amd-ucode" ) };
        option.title = isIntel ? tr( "Intel processor microcode" ) : tr( "AMD processor microcode" );
        option.description = tr( "Fixes for bugs and security issues in the processor itself, loaded every time "
                                 "the computer starts." );
        option.needsRestart = true;
        add( option );
    }

    void graphics()
    {
        const QStringList nvidiaInstalled = installedOf( kNvidiaDriverPackages );
        for ( const auto& gpu : machine.gpus )
        {
            GpuStatus status;
            status.driverInUse = describeKernelDriver( gpu.kernelDriver );
            switch ( gpu.vendor )
            {
            case GpuVendor::Nvidia:
                nvidiaStatus( gpu, nvidiaInstalled, status );
                break;
            case GpuVendor::Amd:
            case GpuVendor::Intel:
                mesaStatus( gpu, status );
                break;
            case GpuVendor::Other:
                break;
            }
            plan.gpus.append( status );
        }
        if ( !hasGpu( GpuVendor::Nvidia ) && !nvidiaInstalled.isEmpty() )
        {
            plan.graphicsNotes << tr( "NVIDIA driver packages are installed (%1), but this computer has no NVIDIA "
                                      "graphics card, so they are not used." )
                                      .arg( joined( nvidiaInstalled ) );
        }

        const auto nvidiaOption = nvidia();
        amd();
        intel();
        if ( nvidiaOption && ( hasGpu( GpuVendor::Intel ) || hasGpu( GpuVendor::Amd ) ) )
        {
            prime( *nvidiaOption );
        }
    }

    void nvidiaStatus( const Gpu& gpu, const QStringList& nvidiaInstalled, GpuStatus& status ) const
    {
        const NvidiaBranch branch = nvidiaBranch( gpu.deviceId );
        status.nvidiaBranch = branch;
        status.installedPackages = nvidiaInstalled;
        const bool inUse = gpu.kernelDriver == QLatin1String( "nvidia" );

        if ( branch == NvidiaBranch::Unsupported )
        {
            status.notes << tr( "No NVIDIA driver supports this card any more: nouveau, the open-source driver, is "
                                "the driver to use." );
            if ( !nvidiaInstalled.isEmpty() )
            {
                status.notes << tr( "The installed NVIDIA packages don't support it." );
            }
            return;
        }
        if ( branch == NvidiaBranch::Unknown )
        {
            status.notes << tr( "This card is not in NVIDIA's list of supported cards, so Archer can't tell which "
                                "NVIDIA driver supports it. nouveau, the open-source driver, works with it." );
        }

        if ( nvidiaInstalled.isEmpty() )
        {
            status.notes << tr( "No NVIDIA driver is installed." );
            return;
        }

        // status.installedPackages lists the packages; the notes say what they mean.
        const NvidiaBranch have = installedNvidiaBranch( nvidiaInstalled );
        if ( isSupportedBranch( branch ) && have != NvidiaBranch::Unknown && have != branch )
        {
            status.notes << ( have == NvidiaBranch::Current
                                  ? tr( "The installed NVIDIA driver does not support this card; %1 does." )
                                  : tr( "The installed NVIDIA driver is not the one made for this card; that is %1." ) )
                                .arg( nvidiaDriverName( branch ) );
        }
        else if ( inUse )
        {
            status.notes << tr( "The NVIDIA driver is installed and in use." );
        }
        else
        {
            status.notes << tr( "The NVIDIA driver is installed but not in use. ALG's boot menu has two entries: the "
                                "NVIDIA driver is used when you start the computer with the NVIDIA entry, or after a "
                                "restart if it was just installed." );
        }
    }

    void mesaStatus( const Gpu& gpu, GpuStatus& status ) const
    {
        const QString mesa = QStringLiteral( "mesa" );
        if ( installed( mesa ) )
        {
            status.installedPackages << mesa;
            status.notes << ( gpu.vendor == GpuVendor::Amd
                                  ? tr( "Mesa provides OpenGL and video decoding for this card." )
                                  : tr( "Mesa provides OpenGL for this card." ) );
        }
        else
        {
            status.notes << tr( "Mesa is not installed. Every desktop needs it; reinstall your desktop's packages." );
        }
    }

    // Adds the NVIDIA driver option for the card's generation and returns it; nothing if there is
    // none (no NVIDIA card, or one no packaged driver supports).
    std::optional< Option > nvidia()
    {
        qsizetype first = -1;
        NvidiaBranch branch = NvidiaBranch::Unknown;
        for ( qsizetype i = 0; i < machine.gpus.size(); ++i )
        {
            const auto& gpu = machine.gpus.at( i );
            if ( gpu.vendor != GpuVendor::Nvidia )
            {
                continue;
            }
            const auto b = nvidiaBranch( gpu.deviceId );
            if ( isSupportedBranch( b ) )
            {
                first = first < 0 ? i : first;
                // With GPUs of different generations, the oldest branch drives them all.
                branch = branch == NvidiaBranch::Unknown ? b : std::min( branch, b );
            }
        }
        if ( first < 0 )
        {
            return std::nullopt;
        }

        Option option;
        option.category = Category::Graphics;
        option.gpuIndex = first;
        option.needsRestart = true;
        QStringList unknownKernels;
        const auto addHeaders = [ & ]
        {
            for ( const auto& kernel : kernels() )
            {
                if ( kKnownKernels.contains( kernel ) )
                {
                    option.packages << kernel + QStringLiteral( "-headers" );
                }
                else
                {
                    unknownKernels << kernel;
                }
            }
        };

        if ( branch == NvidiaBranch::Current )
        {
            option.id = QStringLiteral( "nvidia" );
            option.title = tr( "NVIDIA driver" );
            option.description = tr( "NVIDIA's own driver: full 3D speed, Vulkan, video decoding and power management "
                                     "on this card." );
            const QStringList kernelList = kernels();
            const bool prebuilt = !installed( QStringLiteral( "nvidia-open-dkms" ) )
                && std::all_of( kernelList.begin(),
                                kernelList.end(),
                                []( const QString& k )
                                { return k == QLatin1String( "linux" ) || k == QLatin1String( "linux-lts" ); } );
            if ( prebuilt )
            {
                for ( const auto& kernel : kernelList )
                {
                    option.packages << ( kernel == QLatin1String( "linux" ) ? QStringLiteral( "nvidia-open" )
                                                                            : QStringLiteral( "nvidia-open-lts" ) );
                }
            }
            else
            {
                option.packages << QStringLiteral( "nvidia-open-dkms" );
                addHeaders();
            }
            option.packages << QStringLiteral( "nvidia-utils" ) << QStringLiteral( "nvidia-settings" );
            if ( state.multilibEnabled )
            {
                option.packages << QStringLiteral( "lib32-nvidia-utils" );
            }
        }
        else
        {
            const bool is580 = branch == NvidiaBranch::Legacy580;
            const QString prefix = is580 ? QStringLiteral( "nvidia-580xx" ) : QStringLiteral( "nvidia-470xx" );
            option.id = prefix;
            option.needsChaoticAur = true;
            option.title = is580 ? tr( "NVIDIA 580 legacy driver" ) : tr( "NVIDIA 470 legacy driver" );
            option.description = is580
                ? tr( "The last NVIDIA driver for this card's generation: full 3D speed, Vulkan and video "
                      "decoding." )
                : tr( "The last NVIDIA driver for this card's generation: full 3D speed and Vulkan, best on X11 "
                      "(Wayland support is limited)." );
            option.packages << prefix + QStringLiteral( "-dkms" ) << prefix + QStringLiteral( "-utils" )
                            << prefix + QStringLiteral( "-settings" );
            if ( state.multilibEnabled )
            {
                option.packages << QStringLiteral( "lib32-" ) + prefix + QStringLiteral( "-utils" );
            }
            addHeaders();
        }

        if ( !unknownKernels.isEmpty() )
        {
            option.notes << tr( "Install the headers for %1 yourself, or the driver will not be built for it." )
                                .arg( joined( unknownKernels ) );
        }
        return add( option );
    }

    // Vulkan for an AMD or Intel GPU; the 32-bit driver too with [multilib].
    Option vulkan( const QString& id, const QString& title, const QString& package, qsizetype gpuIndex ) const
    {
        Option option;
        option.id = id;
        option.category = Category::Graphics;
        option.gpuIndex = gpuIndex;
        option.title = title;
        option.packages = { package };
        if ( state.multilibEnabled )
        {
            option.packages << QStringLiteral( "lib32-" ) + package;
            option.description = tr( "Vulkan graphics, including the 32-bit version Steam uses: games and Proton "
                                     "need it." );
        }
        else
        {
            option.description = tr( "Vulkan graphics: games and Proton need it." );
        }
        return option;
    }

    void amd()
    {
        const qsizetype gpu = firstGpu( GpuVendor::Amd );
        if ( gpu < 0 )
        {
            return;
        }
        Option option = vulkan(
            QStringLiteral( "vulkan-amd" ), tr( "Vulkan for AMD graphics" ), QStringLiteral( "vulkan-radeon" ), gpu );
        if ( machine.gpus.at( gpu ).kernelDriver == QLatin1String( "radeon" ) )
        {
            option.notes << tr( "This card uses the older radeon driver; Vulkan works only with amdgpu." );
        }
        add( option );
    }

    void intel()
    {
        const qsizetype gpu = firstGpu( GpuVendor::Intel );
        if ( gpu < 0 )
        {
            return;
        }
        add( vulkan( QStringLiteral( "vulkan-intel" ),
                     tr( "Vulkan for Intel graphics" ),
                     QStringLiteral( "vulkan-intel" ),
                     gpu ) );

        bool anyOld = false;
        bool anyNew = false;
        for ( const auto& g : machine.gpus )
        {
            if ( g.vendor == GpuVendor::Intel )
            {
                ( isPreBroadwellIntel( g.deviceId ) ? anyOld : anyNew ) = true;
            }
        }
        Option video;
        video.id = QStringLiteral( "video-intel" );
        video.category = Category::Graphics;
        video.gpuIndex = gpu;
        video.title = tr( "Hardware video decoding for Intel graphics" );
        video.description = tr( "Video players decode video on the graphics chip instead of the processor, which "
                                "saves power and keeps playback smooth." );
        if ( anyNew )
        {
            video.packages << QStringLiteral( "intel-media-driver" );
        }
        if ( anyOld )
        {
            video.packages << QStringLiteral( "libva-intel-driver" );
        }
        add( video );
    }

    void prime( const Option& nvidiaOption )
    {
        Option option;
        option.id = QStringLiteral( "nvidia-prime" );
        option.category = Category::HybridGraphics;
        option.packages = { QStringLiteral( "nvidia-prime" ) };
        option.title = tr( "Run apps on the NVIDIA card (prime-run)" );
        option.description = tr( "Start a game or app on the NVIDIA card with \"prime-run <app>\"; everything else "
                                 "keeps using the power-saving chip." );
        // nvidia-prime needs the NVIDIA driver's utils package; on its own pacman would pick the
        // current branch's, whatever the card needs.
        if ( !nvidiaOption.installed )
        {
            option.notes << tr( "Install it together with the NVIDIA driver." );
            option.available = nvidiaOption.available;
        }
        add( option );
    }

    void virtualMachine()
    {
        Option option;
        option.category = Category::VirtualMachine;
        option.needsRestart = true;
        QStringList services;
        switch ( machine.virtualization )
        {
        case Virtualization::Kvm:
            option.id = QStringLiteral( "vm-kvm" );
            option.title = tr( "QEMU/KVM guest tools" );
            option.packages = { QStringLiteral( "qemu-guest-agent" ), QStringLiteral( "spice-vdagent" ) };
            option.description = tr( "The host can shut this virtual machine down cleanly, share the clipboard and "
                                     "fit the screen to the window." );
            break;
        case Virtualization::VirtualBox:
            option.id = QStringLiteral( "vm-virtualbox" );
            option.title = tr( "VirtualBox Guest Additions" );
            option.packages = { QStringLiteral( "virtualbox-guest-utils" ) };
            services = { QStringLiteral( "vboxservice.service" ) };
            option.description = tr( "Shared clipboard, shared folders, time sync and automatic screen resizing in "
                                     "VirtualBox." );
            break;
        case Virtualization::VMware:
            option.id = QStringLiteral( "vm-vmware" );
            option.title = tr( "VMware guest tools" );
            option.packages = { QStringLiteral( "open-vm-tools" ) };
            services = { QStringLiteral( "vmtoolsd.service" ), QStringLiteral( "vmware-vmblock-fuse.service" ) };
            option.description = tr( "Shared clipboard, drag and drop, time sync and automatic screen resizing in "
                                     "VMware." );
            break;
        case Virtualization::HyperV:
            option.id = QStringLiteral( "vm-hyperv" );
            option.title = tr( "Hyper-V guest tools" );
            option.packages = { QStringLiteral( "hyperv" ) };
            services = { QStringLiteral( "hv_kvp_daemon.service" ), QStringLiteral( "hv_vss_daemon.service" ) };
            option.description = tr( "Hyper-V can read this virtual machine's network settings and take consistent "
                                     "backups while it runs." );
            break;
        case Virtualization::None:
        case Virtualization::Other:
            return;
        }
        // qemu-guest-agent and spice-vdagent are started by udev; the others' services are not
        // enabled by installing the package.
        if ( !services.isEmpty() )
        {
            option.notes << tr( "After installing, turn on its services with: sudo systemctl enable --now %1" )
                                .arg( services.join( QLatin1Char( ' ' ) ) );
        }
        add( option );
    }
};

}  // namespace

NvidiaBranch
nvidiaBranch( std::uint16_t deviceId )
{
    const auto* end = std::end( kNvidiaRanges );
    const auto* it = std::upper_bound( std::begin( kNvidiaRanges ),
                                       end,
                                       deviceId,
                                       []( std::uint16_t id, const NvidiaRange& r ) { return id < r.first; } );
    if ( it != std::begin( kNvidiaRanges ) && deviceId <= std::prev( it )->last )
    {
        return std::prev( it )->branch;
    }
    return deviceId > lastLegacyDeviceId() ? NvidiaBranch::Current : NvidiaBranch::Unknown;
}

bool
isPreBroadwellIntel( std::uint16_t deviceId )
{
    return std::binary_search( kPreBroadwellIntel.begin(), kPreBroadwellIntel.end(), deviceId );
}

QString
describeKernelDriver( const QString& kernelDriver )
{
    if ( kernelDriver.isEmpty() )
    {
        return tr( "No driver loaded" );
    }
    if ( kernelDriver == QLatin1String( "nvidia" ) )
    {
        return tr( "nvidia (NVIDIA's driver)" );
    }
    if ( kernelDriver == QLatin1String( "nouveau" ) )
    {
        return tr( "nouveau (open-source driver)" );
    }
    if ( kernelDriver == QLatin1String( "amdgpu" ) )
    {
        return tr( "amdgpu (open-source driver)" );
    }
    if ( kernelDriver == QLatin1String( "radeon" ) )
    {
        return tr( "radeon (open-source driver for older AMD cards)" );
    }
    if ( kernelDriver == QLatin1String( "i915" ) || kernelDriver == QLatin1String( "xe" ) )
    {
        return tr( "%1 (open-source driver)" ).arg( kernelDriver );
    }
    return kernelDriver;
}

Plan
describe( const HardwareInfo::Machine& machine, const HardwareInfo::SystemState& state )
{
    return Builder( machine, state ).build();
}

QStringList
packagesToInstall( const QList< Option >& chosen )
{
    QStringList out;
    for ( const auto& option : chosen )
    {
        if ( option.installed || !option.available )
        {
            continue;
        }
        for ( const auto& p : option.missing )
        {
            if ( !out.contains( p ) )
            {
                out << p;
            }
        }
    }
    return out;
}

QStringList
explorerInstallArguments( const QStringList& packages )
{
    QStringList args;
    for ( const auto& p : packages )
    {
        // Package names only: never an empty or option-like argument.
        if ( p.isEmpty() || p.startsWith( QLatin1Char( '-' ) ) || args.contains( p ) )
        {
            continue;
        }
        args << p;
    }
    if ( args.isEmpty() )
    {
        return { };
    }
    args.prepend( QStringLiteral( "--install" ) );
    return args;
}

QStringList
explorerSettingsArguments()
{
    return { QStringLiteral( "--settings" ) };
}

}  // namespace DriverPlan
