#ifndef HARDWARE_H
#define HARDWARE_H

#include "HardwareInfo.h"

#include <QIODevice>
#include <QString>
#include <QStringList>

#include <cstdint>

// Reads HardwareInfo::Machine and HardwareInfo::SystemState from /proc, /sys, the pacman database
// and pacman.conf. Only files are read: no lspci, systemd-detect-virt or pacman process is
// started. Nothing here keeps state or touches a widget, so every function may be called from a
// worker thread (the Hardware and Drivers page runs detect() under QtConcurrent).
namespace Hardware
{

// Where to read from. The defaults are the live system; tests point them at fixture trees.
struct Roots
{
    QString procRoot = QStringLiteral( "/proc" );
    QString sysRoot = QStringLiteral( "/sys" );
    // The first one that exists is used. Arch ships pci.ids in hwdata; the others are where
    // other distributions (and older pciutils builds) put it.
    QStringList pciIdsPaths = { QStringLiteral( "/usr/share/hwdata/pci.ids" ),
                                QStringLiteral( "/usr/share/misc/pci.ids" ),
                                QStringLiteral( "/usr/share/pci.ids" ) };
    QString pacmanDbPath = QStringLiteral( "/var/lib/pacman" );
    QString pacmanConf = QStringLiteral( "/etc/pacman.conf" );
    QString modulesDir = QStringLiteral( "/usr/lib/modules" );
};

// ---- Pure parsers ----

struct CpuInfo
{
    HardwareInfo::Cpu cpu;
    bool hypervisor = false;  // the "hypervisor" CPU flag: the kernel runs under a hypervisor
};

// Parses /proc/cpuinfo: vendor_id, "model name", the number of processor entries and the
// hypervisor flag. Fields missing on non-x86 machines stay at their defaults.
CpuInfo parseCpuInfo( const QString& text );

// MemTotal from /proc/meminfo in KiB; 0 when absent.
std::uint64_t parseMemTotalKiB( const QString& text );

HardwareInfo::CpuVendor cpuVendorFromId( const QString& vendorId );
HardwareInfo::GpuVendor gpuVendorFromPciId( std::uint16_t vendorId );

// A vendor and device name looked up in pci.ids; either is empty when not found.
struct PciName
{
    QString vendor;  // e.g. "NVIDIA Corporation"
    QString device;  // e.g. "AD102 [GeForce RTX 4090]"
};

// Streams a pci.ids file line by line until the device is found (the file is never loaded whole).
PciName lookupPciName( QIODevice& pciIds, std::uint16_t vendorId, std::uint16_t deviceId );

// Opens the first existing path and looks the device up; an empty PciName if none exists.
PciName lookupPciName( const QStringList& pciIdsPaths, std::uint16_t vendorId, std::uint16_t deviceId );

// The name shown for a GPU: "<vendor> <device>" from pci.ids as lspci prints it, else a fallback
// such as "NVIDIA device 0x2684" or "Vendor 0x1af4 device 0x1050".
QString gpuDisplayName( const PciName& name, std::uint16_t vendorId, std::uint16_t deviceId );

// /sys/class/dmi/id fields used to recognise a hypervisor.
struct DmiInfo
{
    QString sysVendor;
    QString productName;
    QString boardVendor;
};

struct VirtualizationResult
{
    HardwareInfo::Virtualization kind = HardwareInfo::Virtualization::None;
    QString name;  // systemd-detect-virt's spelling, e.g. "kvm", "oracle"; empty for None
};

// Recognises the hypervisor from DMI strings, /sys/hypervisor/type ("xen" or empty) and the
// cpuinfo hypervisor flag. Bare metal (no known DMI vendor, no flag) is None.
VirtualizationResult classifyVirtualization( const DmiInfo& dmi, bool hypervisorFlag, const QString& hypervisorType );

// "nvidia-open-620.85.02-3" -> "nvidia-open": a pacman local db directory name without its
// "-pkgver-pkgrel" suffix. Empty if the name has fewer than two '-'.
QString packageNameFromDbEntry( const QString& entry );

// The section names of pacman.conf that are not commented out, in file order, without "options".
QStringList enabledRepositories( const QString& pacmanConfText );

// ---- Readers ----

// Display controllers (PCI class 0x03xxxx) under <sysRoot>/bus/pci/devices, boot GPU first, then
// by slot. Names come from pci.ids via roots.pciIdsPaths.
QList< HardwareInfo::Gpu > readGpus( const Roots& roots = { } );

HardwareInfo::Machine detect( const Roots& roots = { } );

// Every installed package name (the caller filters), installed kernel packages from
// <modulesDir>/*/pkgbase (deduplicated, sorted) and whether [multilib] and [chaotic-aur] are on.
HardwareInfo::SystemState readSystemState( const Roots& roots = { } );

// ---- Helpers for the page ----

// An NVIDIA GPU plus an Intel or AMD one (Optimus / PRIME laptops).
[[nodiscard]] bool hasHybridGraphics( const HardwareInfo::Machine& machine );

// "15.5 GiB", one decimal.
QString formatMemory( std::uint64_t kib );

QString cpuVendorName( HardwareInfo::CpuVendor vendor );
QString gpuVendorName( HardwareInfo::GpuVendor vendor );

// Plain-text summary for "Copy for bug reports". Deliberately not translated: it is pasted into
// bug reports that the developers read.
QString summaryText( const HardwareInfo::Machine& machine, const HardwareInfo::SystemState& state );

}  // namespace Hardware

#endif  // HARDWARE_H
