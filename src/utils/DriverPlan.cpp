#include "DriverPlan.h"

#include "DriverPackages.h"
#include "HelperProtocol.h"

#include <QCoreApplication>

#include <algorithm>
#include <array>
#include <iterator>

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

// Every NVIDIA driver package of every branch, except nvidia-prime (which works with any of
// them). Installing one branch means removing the others' installed packages.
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

QString
tr( const char* text )
{
    return QCoreApplication::translate( "DriverPlan", text );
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

    bool inVirtualMachine() const { return machine.virtualization != Virtualization::None; }

    QStringList kernels() const
    {
        // No kernel found means detection failed; ALG installs `linux`.
        return state.kernels.isEmpty() ? QStringList { QStringLiteral( "linux" ) } : state.kernels;
    }

    bool hasGpu( GpuVendor vendor ) const
    {
        return std::any_of(
            machine.gpus.begin(), machine.gpus.end(), [ vendor ]( const Gpu& g ) { return g.vendor == vendor; } );
    }

    // Fills in the derived flags and adds the item.
    const Item& add( Item item )
    {
        if ( item.kind == Kind::Install )
        {
            item.alreadySatisfied = item.replaces.isEmpty()
                && std::all_of( item.packages.begin(),
                                item.packages.end(),
                                [ this ]( const QString& p ) { return installed( p ); } );
        }
        if ( item.alreadySatisfied )
        {
            item.recommended = false;
            item.installable = true;
            item.note.clear();
        }
        else if ( item.needsChaoticAur && !state.chaoticAurEnabled )
        {
            item.installable = false;
            item.recommended = false;
            item.note = tr( "These packages are in the Chaotic-AUR repository, which is not enabled. Enable it in "
                            "Explorer's Settings tab, then come back to this page." );
        }
        plan.items.append( item );
        return plan.items.last();
    }

    void microcode()
    {
        const auto vendor = machine.cpu.vendor;
        if ( vendor == CpuVendor::Unknown )
        {
            return;
        }
        const QString intel = QStringLiteral( "intel-ucode" );
        const QString amd = QStringLiteral( "amd-ucode" );

        if ( inVirtualMachine() )
        {
            for ( const auto& p : { intel, amd } )
            {
                if ( !installed( p ) )
                {
                    continue;
                }
                Item item;
                item.id = p == intel ? QStringLiteral( "remove-microcode-intel" )
                                     : QStringLiteral( "remove-microcode-amd" );
                item.category = Category::Microcode;
                item.kind = Kind::Remove;
                item.packages = { p };
                item.title = tr( "Remove %1" ).arg( p );
                item.reason = tr( "In a virtual machine the host computer updates the processor's microcode, so this "
                                  "package is not used. Removing it only saves a little space." );
                add( item );
            }
            return;
        }

        const bool isIntel = vendor == CpuVendor::Intel;
        const QString own = isIntel ? intel : amd;
        const QString other = isIntel ? amd : intel;

        Item install;
        install.id = isIntel ? QStringLiteral( "microcode-intel" ) : QStringLiteral( "microcode-amd" );
        install.category = Category::Microcode;
        install.packages = { own };
        install.title = isIntel ? tr( "Intel processor microcode" ) : tr( "AMD processor microcode" );
        install.reason = tr( "Microcode updates fix bugs and security issues in the processor itself. They are "
                             "loaded every time the computer starts." );
        install.recommended = true;
        install.needsReboot = true;
        add( install );

        if ( installed( other ) )
        {
            Item remove;
            remove.id = isIntel ? QStringLiteral( "remove-microcode-amd" ) : QStringLiteral( "remove-microcode-intel" );
            remove.category = Category::Microcode;
            remove.kind = Kind::Remove;
            remove.packages = { other };
            remove.title = tr( "Remove %1" ).arg( other );
            remove.reason = isIntel
                ? tr( "This microcode is for AMD processors and this computer has an Intel one, so it is never "
                      "used. Removing it only saves a little space." )
                : tr( "This microcode is for Intel processors and this computer has an AMD one, so it is never "
                      "used. Removing it only saves a little space." );
            add( remove );
        }
    }

    void graphics()
    {
        const bool nvidiaDriver = nvidia();
        if ( hasGpu( GpuVendor::Amd ) )
        {
            amd();
        }
        if ( hasGpu( GpuVendor::Intel ) )
        {
            intel();
        }
        xf86VideoIntel();
        if ( nvidiaDriver && ( hasGpu( GpuVendor::Intel ) || hasGpu( GpuVendor::Amd ) ) )
        {
            prime();
        }
    }

    // Returns whether an NVIDIA driver is installed or can be installed (for nvidia-prime).
    bool nvidia()
    {
        bool anyNvidia = false;
        bool anyUnsupported = false;
        NvidiaBranch branch = NvidiaBranch::Unknown;
        for ( const auto& gpu : machine.gpus )
        {
            if ( gpu.vendor != GpuVendor::Nvidia )
            {
                continue;
            }
            anyNvidia = true;
            const auto b = nvidiaBranch( gpu.deviceId );
            if ( b == NvidiaBranch::Unsupported )
            {
                anyUnsupported = true;
            }
            else if ( b != NvidiaBranch::Unknown )
            {
                // With GPUs of different generations, the oldest branch drives them all.
                branch = branch == NvidiaBranch::Unknown ? b : std::min( branch, b );
            }
        }

        if ( !anyNvidia )
        {
            removeNvidia(
                QStringLiteral( "remove-nvidia-unused" ),
                tr( "No NVIDIA graphics card was found, so the NVIDIA driver is not used. Removing it saves space; "
                    "keep it if you plan to add an NVIDIA card." ),
                false );
            return false;
        }
        if ( branch == NvidiaBranch::Unknown )
        {
            if ( anyUnsupported )
            {
                removeNvidia(
                    QStringLiteral( "remove-nvidia" ),
                    tr( "NVIDIA no longer makes a driver for this graphics card, so it is driven by nouveau, the "
                        "open-source driver in Linux. The installed NVIDIA packages don't support the card and keep "
                        "nouveau from loading." ),
                    true );
            }
            return false;
        }

        Item item;
        item.category = Category::Graphics;
        item.recommended = true;
        item.needsReboot = true;
        QStringList unknownKernels;
        const auto addHeaders = [ & ]
        {
            for ( const auto& kernel : kernels() )
            {
                const QString headers = kernel + QStringLiteral( "-headers" );
                if ( DriverPackages::isDriverPackage( headers.toStdString() ) )
                {
                    item.packages << headers;
                }
                else
                {
                    unknownKernels << kernel;
                }
            }
        };

        if ( branch == NvidiaBranch::Current )
        {
            item.id = QStringLiteral( "nvidia" );
            item.title = tr( "NVIDIA driver" );
            item.reason = tr( "The NVIDIA driver with open kernel modules, NVIDIA's recommended driver for this "
                              "card. It gives full 3D acceleration, Vulkan, video decoding and power management." );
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
                    item.packages << ( kernel == QLatin1String( "linux" ) ? QStringLiteral( "nvidia-open" )
                                                                          : QStringLiteral( "nvidia-open-lts" ) );
                }
            }
            else
            {
                item.packages << QStringLiteral( "nvidia-open-dkms" );
                addHeaders();
                item.reason += QLatin1Char( ' ' )
                    + tr( "It is built for each installed kernel (DKMS), which needs that kernel's headers." );
            }
            item.packages << QStringLiteral( "nvidia-utils" ) << QStringLiteral( "nvidia-settings" );
            if ( state.multilibEnabled )
            {
                item.packages << QStringLiteral( "lib32-nvidia-utils" );
            }
        }
        else
        {
            const bool is580 = branch == NvidiaBranch::Legacy580;
            const QString prefix = is580 ? QStringLiteral( "nvidia-580xx" ) : QStringLiteral( "nvidia-470xx" );
            item.id = prefix;
            item.needsChaoticAur = true;
            item.title = is580 ? tr( "NVIDIA 580 legacy driver" ) : tr( "NVIDIA 470 legacy driver" );
            item.reason = is580
                ? tr( "Current NVIDIA drivers no longer support this card (Maxwell, Pascal or Volta). The 580 "
                      "legacy driver is the last one that does; it is built for each installed kernel (DKMS)." )
                : tr( "Current NVIDIA drivers no longer support this card (Kepler). The 470 legacy driver is the "
                      "last one that does; it is built for each installed kernel (DKMS). It works best with X11; "
                      "Wayland support is limited." );
            item.packages << prefix + QStringLiteral( "-dkms" ) << prefix + QStringLiteral( "-utils" )
                          << prefix + QStringLiteral( "-settings" );
            if ( state.multilibEnabled )
            {
                item.packages << QStringLiteral( "lib32-" ) + prefix + QStringLiteral( "-utils" );
            }
            addHeaders();
        }

        if ( !unknownKernels.isEmpty() )
        {
            item.reason += QLatin1Char( ' ' )
                + tr( "Install the headers for %1 yourself, or the driver will not be built for it." )
                      .arg( unknownKernels.join( QStringLiteral( ", " ) ) );
        }
        for ( const auto& p : installedOf( kNvidiaDriverPackages ) )
        {
            if ( !item.packages.contains( p ) )
            {
                item.replaces << p;
            }
        }
        if ( !item.replaces.isEmpty() )
        {
            item.reason += QLatin1Char( ' ' )
                + tr( "This replaces the NVIDIA packages installed now (%1)." )
                      .arg( item.replaces.join( QStringLiteral( ", " ) ) );
            // nvidia-prime depends on nvidia-utils, which every branch's utils package provides. The
            // old branch is removed in a transaction of its own before the new one is installed
            // (archer-helper install-drivers), and pacman refuses that removal while nvidia-prime
            // still needs it. So nvidia-prime is removed with the old branch and installed again
            // with the new one.
            const QString prime = QStringLiteral( "nvidia-prime" );
            if ( installed( prime ) )
            {
                item.replaces << prime;
                item.packages << prime;
            }
        }

        const auto& added = add( item );
        return added.installable;
    }

    void removeNvidia( const QString& id, const QString& reason, bool recommended )
    {
        // nvidia-prime depends on nvidia-utils, so it has to go in the same transaction.
        auto packages = installedOf( kNvidiaDriverPackages + QStringList { QStringLiteral( "nvidia-prime" ) } );
        if ( packages.isEmpty() )
        {
            return;
        }
        Item item;
        item.id = id;
        item.category = Category::Graphics;
        item.kind = Kind::Remove;
        item.packages = packages;
        item.title = tr( "Remove the NVIDIA driver" );
        item.reason = reason;
        item.recommended = recommended;
        item.needsReboot = true;
        add( item );
    }

    QStringList mesaPackages( const QString& vulkan ) const
    {
        QStringList packages { QStringLiteral( "mesa" ), vulkan };
        if ( state.multilibEnabled )
        {
            packages << QStringLiteral( "lib32-mesa" ) << QStringLiteral( "lib32-" ) + vulkan;
        }
        return packages;
    }

    void amd()
    {
        Item item;
        item.id = QStringLiteral( "mesa-amd" );
        item.category = Category::Graphics;
        item.packages = mesaPackages( QStringLiteral( "vulkan-radeon" ) );
        item.title = tr( "AMD graphics (Mesa)" );
        item.reason = tr( "The open-source AMD driver is part of Linux. Mesa adds OpenGL and video decoding, and "
                          "vulkan-radeon adds Vulkan, which many games and Proton need." );
        if ( state.multilibEnabled )
        {
            item.reason += QLatin1Char( ' ' ) + tr( "The 32-bit versions are for Steam and older games." );
        }
        item.recommended = true;
        add( item );
    }

    void intel()
    {
        bool anyOld = false;
        bool anyNew = false;
        for ( const auto& gpu : machine.gpus )
        {
            if ( gpu.vendor == GpuVendor::Intel )
            {
                ( isPreBroadwellIntel( gpu.deviceId ) ? anyOld : anyNew ) = true;
            }
        }
        Item item;
        item.id = QStringLiteral( "mesa-intel" );
        item.category = Category::Graphics;
        item.packages = mesaPackages( QStringLiteral( "vulkan-intel" ) );
        if ( anyNew )
        {
            item.packages << QStringLiteral( "intel-media-driver" );
        }
        if ( anyOld )
        {
            item.packages << QStringLiteral( "libva-intel-driver" );
        }
        item.title = tr( "Intel graphics (Mesa)" );
        item.reason = tr( "The open-source Intel driver is part of Linux. Mesa adds OpenGL, vulkan-intel adds "
                          "Vulkan, and the VA-API driver lets video players decode video on the graphics chip." );
        if ( state.multilibEnabled )
        {
            item.reason += QLatin1Char( ' ' ) + tr( "The 32-bit versions are for Steam and older games." );
        }
        item.recommended = true;
        add( item );
    }

    void xf86VideoIntel()
    {
        const QString package = QStringLiteral( "xf86-video-intel" );
        if ( !installed( package ) )
        {
            return;
        }
        Item item;
        item.id = QStringLiteral( "remove-xf86-video-intel" );
        item.category = Category::Graphics;
        item.kind = Kind::Remove;
        item.packages = { package };
        item.title = tr( "Remove the old Intel X11 driver" );
        item.reason = hasGpu( GpuVendor::Intel )
            ? tr( "xf86-video-intel is no longer developed. The modesetting driver built into X11 is the better "
                  "default for Intel graphics and has fewer display glitches. Wayland sessions don't use either." )
            : tr( "xf86-video-intel is an X11 driver for Intel graphics, and this computer has none, so it is "
                  "never used." );
        item.needsReboot = true;
        add( item );
    }

    void prime()
    {
        Item item;
        item.id = QStringLiteral( "nvidia-prime" );
        item.category = Category::HybridGraphics;
        item.packages = { QStringLiteral( "nvidia-prime" ) };
        item.title = tr( "Run apps on the NVIDIA card (prime-run)" );
        item.reason = tr( "This computer has two graphics chips. Apps run on the power-saving one by default; with "
                          "nvidia-prime you can start a game or app on the NVIDIA card with \"prime-run <app>\"." );
        add( item );
    }

    void virtualMachine()
    {
        Item item;
        item.category = Category::VirtualMachine;
        item.recommended = true;
        item.needsReboot = true;
        switch ( machine.virtualization )
        {
        case Virtualization::Kvm:
            item.id = QStringLiteral( "vm-kvm" );
            item.title = tr( "QEMU/KVM guest tools" );
            item.packages = { QStringLiteral( "qemu-guest-agent" ), QStringLiteral( "spice-vdagent" ) };
            item.reason = tr( "Lets the host shut this virtual machine down cleanly, share the clipboard and resize "
                              "the screen to fit the window. Both start automatically when the VM provides them." );
            break;
        case Virtualization::VirtualBox:
            item.id = QStringLiteral( "vm-virtualbox" );
            item.title = tr( "VirtualBox Guest Additions" );
            item.packages = { QStringLiteral( "virtualbox-guest-utils" ) };
            item.services = { QStringLiteral( "vboxservice.service" ) };
            item.reason = tr( "Shared clipboard, shared folders, time sync and automatic screen resizing in "
                              "VirtualBox." );
            break;
        case Virtualization::VMware:
            item.id = QStringLiteral( "vm-vmware" );
            item.title = tr( "VMware guest tools" );
            item.packages = { QStringLiteral( "open-vm-tools" ) };
            item.services = { QStringLiteral( "vmtoolsd.service" ), QStringLiteral( "vmware-vmblock-fuse.service" ) };
            item.reason = tr( "Shared clipboard, drag and drop, time sync and automatic screen resizing in VMware." );
            break;
        case Virtualization::HyperV:
            item.id = QStringLiteral( "vm-hyperv" );
            item.title = tr( "Hyper-V guest tools" );
            item.packages = { QStringLiteral( "hyperv" ) };
            item.services = { QStringLiteral( "hv_kvp_daemon.service" ), QStringLiteral( "hv_vss_daemon.service" ) };
            item.reason = tr( "Lets Hyper-V read this virtual machine's network settings and take consistent "
                              "backups while it runs." );
            break;
        case Virtualization::None:
        case Virtualization::Other:
            return;
        }
        add( item );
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

Plan
recommend( const HardwareInfo::Machine& machine, const HardwareInfo::SystemState& state )
{
    return Builder( machine, state ).build();
}

Changes
changes( const QList< Item >& items )
{
    Changes out;
    const auto addAll = []( QStringList& list, const QStringList& names )
    {
        for ( const auto& name : names )
        {
            if ( !list.contains( name ) )
            {
                list << name;
            }
        }
    };
    for ( const auto& item : items )
    {
        if ( item.alreadySatisfied || !item.installable )
        {
            continue;
        }
        if ( item.kind == Kind::Remove )
        {
            addAll( out.remove, item.packages );
            continue;
        }
        addAll( out.install, item.packages );
        addAll( out.remove, item.replaces );
        addAll( out.enable, item.services );
    }
    return out;
}

QStringList
helperArgs( const QList< Item >& items )
{
    const Changes c = changes( items );
    if ( c.isEmpty() )
    {
        return { };
    }
    QStringList args { QString::fromLatin1( HelperProtocol::kVerbInstallDrivers ) };
    const auto addOption = [ &args ]( const char* option, const QStringList& names )
    {
        for ( const auto& name : names )
        {
            args << QString::fromLatin1( option ) << name;
        }
    };
    addOption( HelperProtocol::kOptRemove, c.remove );
    addOption( HelperProtocol::kOptInstall, c.install );
    addOption( HelperProtocol::kOptEnable, c.enable );
    return args;
}

bool
touchesMicrocode( const Changes& changes )
{
    const auto isMicrocode
        = []( const QString& p ) { return p == QLatin1String( "amd-ucode" ) || p == QLatin1String( "intel-ucode" ); };
    return std::any_of( changes.install.begin(), changes.install.end(), isMicrocode )
        || std::any_of( changes.remove.begin(), changes.remove.end(), isMicrocode );
}

QSet< QString >
candidatePackages()
{
    QSet< QString > out;
    for ( const auto p : DriverPackages::kPackages )
    {
        out.insert( QString::fromUtf8( p.data(), static_cast< qsizetype >( p.size() ) ) );
    }
    return out;
}

}  // namespace DriverPlan
