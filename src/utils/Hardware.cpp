#include "Hardware.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>

#include <algorithm>

using HardwareInfo::CpuVendor;
using HardwareInfo::GpuVendor;
using HardwareInfo::Virtualization;

namespace Hardware
{

namespace
{

// The whole file, or an empty string if it cannot be read. QFile::readAll() reads procfs and
// sysfs files to EOF even though they report a size of 0.
QString
readTextFile( const QString& path )
{
    QFile file( path );
    if ( !file.open( QIODevice::ReadOnly | QIODevice::Text ) )
    {
        return { };
    }
    return QString::fromUtf8( file.readAll() );
}

QString
readTrimmed( const QString& path )
{
    return readTextFile( path ).trimmed();
}

// "0x10de" or "10de" -> 0x10de; 0 and ok = false on anything else.
std::uint32_t
parseHex( QString text, bool* ok )
{
    text = text.trimmed();
    if ( text.startsWith( QLatin1String( "0x" ), Qt::CaseInsensitive ) )
    {
        text = text.mid( 2 );
    }
    return text.toUInt( ok, 16 );
}

QString
hex4( std::uint16_t value )
{
    return QStringLiteral( "%1" ).arg( value, 4, 16, QLatin1Char( '0' ) );
}

}  // namespace

// ---- Pure parsers ----

CpuInfo
parseCpuInfo( const QString& text )
{
    CpuInfo info;
    const auto lines = text.split( QLatin1Char( '\n' ) );
    for ( const auto& line : lines )
    {
        const auto colon = line.indexOf( QLatin1Char( ':' ) );
        if ( colon < 0 )
        {
            continue;
        }
        const auto key = line.left( colon ).trimmed();
        const auto value = line.mid( colon + 1 ).trimmed();
        if ( key == QLatin1String( "processor" ) )
        {
            ++info.cpu.threads;
        }
        else if ( key == QLatin1String( "vendor_id" ) && info.cpu.vendorId.isEmpty() )
        {
            info.cpu.vendorId = value;
            info.cpu.vendor = cpuVendorFromId( value );
        }
        else if ( key == QLatin1String( "model name" ) && info.cpu.model.isEmpty() )
        {
            info.cpu.model = value;
        }
        else if ( key == QLatin1String( "flags" ) && !info.hypervisor )
        {
            info.hypervisor = value.split( QLatin1Char( ' ' ), Qt::SkipEmptyParts ).contains( "hypervisor" );
        }
    }
    return info;
}

std::uint64_t
parseMemTotalKiB( const QString& text )
{
    const auto lines = text.split( QLatin1Char( '\n' ) );
    for ( const auto& line : lines )
    {
        if ( !line.startsWith( QLatin1String( "MemTotal:" ) ) )
        {
            continue;
        }
        // "MemTotal:       32562148 kB"
        const auto fields = line.mid( 9 ).split( QLatin1Char( ' ' ), Qt::SkipEmptyParts );
        if ( fields.isEmpty() )
        {
            return 0;
        }
        bool ok = false;
        const auto value = fields.first().toULongLong( &ok );
        return ok ? value : 0;
    }
    return 0;
}

CpuVendor
cpuVendorFromId( const QString& vendorId )
{
    if ( vendorId == QLatin1String( "GenuineIntel" ) )
    {
        return CpuVendor::Intel;
    }
    if ( vendorId == QLatin1String( "AuthenticAMD" ) )
    {
        return CpuVendor::Amd;
    }
    return CpuVendor::Unknown;
}

GpuVendor
gpuVendorFromPciId( std::uint16_t vendorId )
{
    switch ( vendorId )
    {
    case 0x8086:
        return GpuVendor::Intel;
    case 0x1002:
        return GpuVendor::Amd;
    case 0x10de:
        return GpuVendor::Nvidia;
    default:
        return GpuVendor::Other;
    }
}

PciName
lookupPciName( QIODevice& pciIds, std::uint16_t vendorId, std::uint16_t deviceId )
{
    // Vendor lines are "vvvv  Name", device lines "\tdddd  Name", subsystem lines "\t\t...".
    // Vendors are sorted by id, so the scan stops at the first vendor past the one asked for.
    PciName result;
    bool inVendor = false;
    while ( !pciIds.atEnd() )
    {
        auto line = pciIds.readLine();
        while ( line.endsWith( '\n' ) || line.endsWith( '\r' ) )
        {
            line.chop( 1 );
        }
        if ( line.isEmpty() || line.startsWith( '#' ) )
        {
            continue;
        }
        if ( line.startsWith( "\t\t" ) )
        {
            continue;
        }
        if ( line.startsWith( '\t' ) )
        {
            if ( !inVendor || line.size() < 6 )
            {
                continue;
            }
            bool ok = false;
            const auto id = line.mid( 1, 4 ).toUShort( &ok, 16 );
            if ( ok && id == deviceId )
            {
                result.device = QString::fromUtf8( line.mid( 5 ) ).trimmed();
                return result;
            }
            continue;
        }
        if ( inVendor )
        {
            return result;  // the vendor's device list ended without the device
        }
        if ( line.size() < 6 || line.at( 4 ) != ' ' )
        {
            continue;  // e.g. the "C xx  class" section at the end of the file
        }
        bool ok = false;
        const auto id = line.left( 4 ).toUShort( &ok, 16 );
        if ( !ok )
        {
            continue;
        }
        if ( id == vendorId )
        {
            result.vendor = QString::fromUtf8( line.mid( 4 ) ).trimmed();
            inVendor = true;
        }
        else if ( id > vendorId )
        {
            return result;
        }
    }
    return result;
}

PciName
lookupPciName( const QStringList& pciIdsPaths, std::uint16_t vendorId, std::uint16_t deviceId )
{
    for ( const auto& path : pciIdsPaths )
    {
        QFile file( path );
        if ( file.open( QIODevice::ReadOnly ) )
        {
            return lookupPciName( file, vendorId, deviceId );
        }
    }
    return { };
}

QString
gpuDisplayName( const PciName& name, std::uint16_t vendorId, std::uint16_t deviceId )
{
    if ( !name.vendor.isEmpty() && !name.device.isEmpty() )
    {
        return name.vendor + QLatin1Char( ' ' ) + name.device;
    }
    QString vendor = name.vendor;
    if ( vendor.isEmpty() )
    {
        const auto known = gpuVendorFromPciId( vendorId );
        vendor = known == GpuVendor::Other
            ? QCoreApplication::translate( "Hardware", "Vendor 0x%1" ).arg( hex4( vendorId ) )
            : gpuVendorName( known );
    }
    return QCoreApplication::translate( "Hardware", "%1 device 0x%2" ).arg( vendor, hex4( deviceId ) );
}

VirtualizationResult
classifyVirtualization( const DmiInfo& dmi, bool hypervisorFlag, const QString& hypervisorType )
{
    const auto vendorIs = [ & ]( const char* prefix )
    {
        return dmi.sysVendor.startsWith( QLatin1String( prefix ), Qt::CaseInsensitive )
            || dmi.boardVendor.startsWith( QLatin1String( prefix ), Qt::CaseInsensitive );
    };
    const auto productHas
        = [ & ]( const char* text ) { return dmi.productName.contains( QLatin1String( text ), Qt::CaseInsensitive ); };

    // QEMU/KVM: plain QEMU machines, and the RHEV/oVirt, OpenStack and KubeVirt flavours. Under
    // KVM acceleration (virt-manager, GNOME Boxes) systemd-detect-virt prints "kvm".
    if ( vendorIs( "QEMU" ) || vendorIs( "KVM" ) || vendorIs( "Red Hat" ) || vendorIs( "oVirt" )
         || vendorIs( "OpenStack" ) || vendorIs( "KubeVirt" ) || dmi.productName.startsWith( QLatin1String( "KVM" ) )
         || productHas( "QEMU" ) )
    {
        return { Virtualization::Kvm, QStringLiteral( "kvm" ) };
    }
    if ( vendorIs( "innotek" ) || productHas( "VirtualBox" ) )
    {
        return { Virtualization::VirtualBox, QStringLiteral( "oracle" ) };
    }
    if ( vendorIs( "VMware" ) || vendorIs( "VMW" ) )
    {
        return { Virtualization::VMware, QStringLiteral( "vmware" ) };
    }
    // Surface devices also say "Microsoft Corporation"; only the Hyper-V guest is a "Virtual Machine".
    if ( vendorIs( "Microsoft Corporation" ) && productHas( "Virtual Machine" ) )
    {
        return { Virtualization::HyperV, QStringLiteral( "microsoft" ) };
    }
    if ( hypervisorType.trimmed() == QLatin1String( "xen" ) || vendorIs( "Xen" ) )
    {
        return { Virtualization::Other, QStringLiteral( "xen" ) };
    }
    if ( vendorIs( "Parallels" ) )
    {
        return { Virtualization::Other, QStringLiteral( "parallels" ) };
    }
    if ( vendorIs( "Bochs" ) )
    {
        return { Virtualization::Other, QStringLiteral( "bochs" ) };
    }
    if ( hypervisorFlag )
    {
        // EC2 and GCE also sell bare-metal machines with the same DMI vendor, hence the flag.
        if ( vendorIs( "Amazon EC2" ) )
        {
            return { Virtualization::Other, QStringLiteral( "amazon" ) };
        }
        if ( vendorIs( "Google" ) )
        {
            return { Virtualization::Other, QStringLiteral( "google" ) };
        }
        return { Virtualization::Other, QStringLiteral( "vm-other" ) };
    }
    return { };
}

QString
packageNameFromDbEntry( const QString& entry )
{
    const auto relDash = entry.lastIndexOf( QLatin1Char( '-' ) );
    if ( relDash <= 0 )
    {
        return { };
    }
    const auto verDash = entry.lastIndexOf( QLatin1Char( '-' ), relDash - 1 );
    if ( verDash <= 0 )
    {
        return { };
    }
    return entry.left( verDash );
}

QStringList
enabledRepositories( const QString& pacmanConfText )
{
    QStringList repositories;
    const auto lines = pacmanConfText.split( QLatin1Char( '\n' ) );
    for ( const auto& rawLine : lines )
    {
        const auto line = rawLine.trimmed();
        if ( !line.startsWith( QLatin1Char( '[' ) ) )
        {
            continue;  // includes "#[multilib]"
        }
        const auto close = line.indexOf( QLatin1Char( ']' ) );
        if ( close < 2 )
        {
            continue;
        }
        const auto name = line.mid( 1, close - 1 ).trimmed();
        if ( !name.isEmpty() && name != QLatin1String( "options" ) && !repositories.contains( name ) )
        {
            repositories.append( name );
        }
    }
    return repositories;
}

// ---- Readers ----

QList< HardwareInfo::Gpu >
readGpus( const Roots& roots )
{
    QList< HardwareInfo::Gpu > gpus;
    const QDir devices( roots.sysRoot + QStringLiteral( "/bus/pci/devices" ) );
    const auto slotNames = devices.entryList( QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name );
    for ( const auto& slot : slotNames )
    {
        const auto path = devices.filePath( slot );
        bool ok = false;
        const auto pciClass = parseHex( readTrimmed( path + QStringLiteral( "/class" ) ), &ok );
        if ( !ok || ( pciClass >> 16 ) != 0x03 )
        {
            continue;
        }

        HardwareInfo::Gpu gpu;
        gpu.pciSlot = slot;
        gpu.vendorId
            = static_cast< std::uint16_t >( parseHex( readTrimmed( path + QStringLiteral( "/vendor" ) ), &ok ) );
        gpu.deviceId
            = static_cast< std::uint16_t >( parseHex( readTrimmed( path + QStringLiteral( "/device" ) ), &ok ) );
        gpu.vendor = gpuVendorFromPciId( gpu.vendorId );
        gpu.bootVga = readTrimmed( path + QStringLiteral( "/boot_vga" ) ) == QLatin1String( "1" );
        const QFileInfo driver( path + QStringLiteral( "/driver" ) );
        if ( driver.isSymLink() )
        {
            gpu.kernelDriver = QFileInfo( driver.symLinkTarget() ).fileName();
        }
        gpu.name = gpuDisplayName(
            lookupPciName( roots.pciIdsPaths, gpu.vendorId, gpu.deviceId ), gpu.vendorId, gpu.deviceId );
        gpus.append( gpu );
    }
    std::stable_sort( gpus.begin(),
                      gpus.end(),
                      []( const HardwareInfo::Gpu& a, const HardwareInfo::Gpu& b )
                      {
                          if ( a.bootVga != b.bootVga )
                          {
                              return a.bootVga;
                          }
                          return a.pciSlot < b.pciSlot;
                      } );
    return gpus;
}

HardwareInfo::Machine
detect( const Roots& roots )
{
    HardwareInfo::Machine machine;
    const auto cpuInfo = parseCpuInfo( readTextFile( roots.procRoot + QStringLiteral( "/cpuinfo" ) ) );
    machine.cpu = cpuInfo.cpu;
    machine.memoryKiB = parseMemTotalKiB( readTextFile( roots.procRoot + QStringLiteral( "/meminfo" ) ) );
    machine.gpus = readGpus( roots );

    const auto dmiDir = roots.sysRoot + QStringLiteral( "/class/dmi/id/" );
    const DmiInfo dmi { readTrimmed( dmiDir + QStringLiteral( "sys_vendor" ) ),
                        readTrimmed( dmiDir + QStringLiteral( "product_name" ) ),
                        readTrimmed( dmiDir + QStringLiteral( "board_vendor" ) ) };
    const auto virt = classifyVirtualization(
        dmi, cpuInfo.hypervisor, readTrimmed( roots.sysRoot + QStringLiteral( "/hypervisor/type" ) ) );
    machine.virtualization = virt.kind;
    machine.virtualizationName = virt.name;
    return machine;
}

HardwareInfo::SystemState
readSystemState( const Roots& roots )
{
    HardwareInfo::SystemState state;

    const QDir local( roots.pacmanDbPath + QStringLiteral( "/local" ) );
    const auto entries = local.entryList( QDir::Dirs | QDir::NoDotAndDotDot );
    state.installedPackages.reserve( entries.size() );
    for ( const auto& entry : entries )
    {
        const auto name = packageNameFromDbEntry( entry );
        if ( !name.isEmpty() )
        {
            state.installedPackages.insert( name );
        }
    }

    const QDir modules( roots.modulesDir );
    QSet< QString > kernels;
    for ( const auto& release : modules.entryList( QDir::Dirs | QDir::NoDotAndDotDot ) )
    {
        const auto pkgbase = readTrimmed( modules.filePath( release ) + QStringLiteral( "/pkgbase" ) );
        if ( !pkgbase.isEmpty() )
        {
            kernels.insert( pkgbase );
        }
    }
    state.kernels = QStringList( kernels.begin(), kernels.end() );
    state.kernels.sort();

    const auto repositories = enabledRepositories( readTextFile( roots.pacmanConf ) );
    state.multilibEnabled = repositories.contains( QStringLiteral( "multilib" ) );
    state.chaoticAurEnabled = repositories.contains( QStringLiteral( "chaotic-aur" ) );
    return state;
}

// ---- Helpers for the page ----

bool
hasHybridGraphics( const HardwareInfo::Machine& machine )
{
    const auto has = [ & ]( GpuVendor vendor )
    {
        return std::any_of( machine.gpus.cbegin(),
                            machine.gpus.cend(),
                            [ vendor ]( const HardwareInfo::Gpu& gpu ) { return gpu.vendor == vendor; } );
    };
    return has( GpuVendor::Nvidia ) && ( has( GpuVendor::Intel ) || has( GpuVendor::Amd ) );
}

QString
formatMemory( std::uint64_t kib )
{
    return QString::number( static_cast< double >( kib ) / ( 1024.0 * 1024.0 ), 'f', 1 ) + QStringLiteral( " GiB" );
}

QString
cpuVendorName( CpuVendor vendor )
{
    switch ( vendor )
    {
    case CpuVendor::Intel:
        return QStringLiteral( "Intel" );
    case CpuVendor::Amd:
        return QStringLiteral( "AMD" );
    case CpuVendor::Unknown:
        break;
    }
    return QStringLiteral( "unknown" );
}

QString
gpuVendorName( GpuVendor vendor )
{
    switch ( vendor )
    {
    case GpuVendor::Intel:
        return QStringLiteral( "Intel" );
    case GpuVendor::Amd:
        return QStringLiteral( "AMD" );
    case GpuVendor::Nvidia:
        return QStringLiteral( "NVIDIA" );
    case GpuVendor::Other:
        break;
    }
    return QStringLiteral( "other" );
}

QString
summaryText( const HardwareInfo::Machine& machine, const HardwareInfo::SystemState& state )
{
    QStringList lines;
    const auto version = QCoreApplication::applicationVersion();
    if ( !version.isEmpty() )
    {
        lines << QStringLiteral( "archer %1" ).arg( version );
    }

    const auto& cpu = machine.cpu;
    lines << QStringLiteral( "CPU: %1 (%2%3, %4 threads)" )
                 .arg( cpu.model.isEmpty() ? QStringLiteral( "unknown model" ) : cpu.model,
                       cpuVendorName( cpu.vendor ),
                       cpu.vendorId.isEmpty() ? QString() : QStringLiteral( " %1" ).arg( cpu.vendorId ),
                       QString::number( cpu.threads ) );

    if ( machine.gpus.isEmpty() )
    {
        lines << QStringLiteral( "GPU: none found" );
    }
    for ( qsizetype i = 0; i < machine.gpus.size(); ++i )
    {
        const auto& gpu = machine.gpus.at( i );
        lines << QStringLiteral( "GPU %1: %2 [%3:%4] at %5, %6%7" )
                     .arg( QString::number( i + 1 ),
                           gpu.name,
                           hex4( gpu.vendorId ),
                           hex4( gpu.deviceId ),
                           gpu.pciSlot,
                           gpu.kernelDriver.isEmpty() ? QStringLiteral( "no driver" )
                                                      : QStringLiteral( "driver %1" ).arg( gpu.kernelDriver ),
                           gpu.bootVga ? QStringLiteral( ", boot GPU" ) : QString() );
    }
    if ( hasHybridGraphics( machine ) )
    {
        lines << QStringLiteral( "Hybrid graphics: yes" );
    }

    lines << QStringLiteral( "Memory: %1" ).arg( formatMemory( machine.memoryKiB ) );
    lines << QStringLiteral( "Virtualization: %1" )
                 .arg( machine.virtualizationName.isEmpty() ? QStringLiteral( "none" ) : machine.virtualizationName );
    lines << QStringLiteral( "Kernels: %1" )
                 .arg( state.kernels.isEmpty() ? QStringLiteral( "none found" ) : state.kernels.join( ", " ) );
    const auto onOff
        = []( bool enabled ) { return enabled ? QStringLiteral( "enabled" ) : QStringLiteral( "disabled" ); };
    lines << QStringLiteral( "multilib: %1" ).arg( onOff( state.multilibEnabled ) );
    lines << QStringLiteral( "chaotic-aur: %1" ).arg( onOff( state.chaoticAurEnabled ) );
    return lines.join( QLatin1Char( '\n' ) ) + QLatin1Char( '\n' );
}

}  // namespace Hardware
