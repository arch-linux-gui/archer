#include "utils/Hardware.h"

#include <catch2/catch_test_macros.hpp>

#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>

using HardwareInfo::CpuVendor;
using HardwareInfo::GpuVendor;
using HardwareInfo::Virtualization;

namespace
{

const QString PCI_IDS = QStringLiteral( ARCHER_TEST_FIXTURES_DIR ) + "/hardware/pci.ids";

void
writeFile( const QString& path, const QByteArray& content )
{
    REQUIRE( QDir().mkpath( QFileInfo( path ).absolutePath() ) );
    QFile file( path );
    REQUIRE( file.open( QIODevice::WriteOnly ) );
    REQUIRE( file.write( content ) == content.size() );
}

const QByteArray INTEL_CPUINFO = R"(processor	: 0
vendor_id	: GenuineIntel
cpu family	: 6
model		: 154
model name	: 12th Gen Intel(R) Core(TM) i7-1260P
stepping	: 3
flags		: fpu vme de pse tsc msr pae mce cx8 apic sep mtrr pge mca cmov pat pse36 clflush dts acpi mmx fxsr sse sse2 ss ht tm pbe syscall nx pdpe1gb rdtscp lm constant_tsc art arch_perfmon pebs bts rep_good nopl xtopology nonstop_tsc cpuid aperfmperf tsc_known_freq pni pclmulqdq dtes64 monitor ds_cpl vmx smx est tm2 ssse3 sdbg fma cx16 xtpr pdcm sse4_1 sse4_2 x2apic movbe popcnt
bugs		: spectre_v1 spectre_v2 spec_store_bypass swapgs eibrs_pbrsb

processor	: 1
vendor_id	: GenuineIntel
cpu family	: 6
model name	: 12th Gen Intel(R) Core(TM) i7-1260P
flags		: fpu vme de pse tsc msr pae mce

processor	: 2
vendor_id	: GenuineIntel
model name	: 12th Gen Intel(R) Core(TM) i7-1260P

processor	: 3
vendor_id	: GenuineIntel
model name	: 12th Gen Intel(R) Core(TM) i7-1260P
)";

const QByteArray AMD_CPUINFO = R"(processor	: 0
vendor_id	: AuthenticAMD
cpu family	: 25
model		: 97
model name	: AMD Ryzen 7 7700X 8-Core Processor
flags		: fpu vme de pse tsc msr pae mce cx8 apic sep mtrr pge mca cmov pat pse36 clflush mmx fxsr sse sse2 ht syscall nx mmxext fxsr_opt pdpe1gb rdtscp lm constant_tsc rep_good amd_lbr_v2 nopl svm

processor	: 1
vendor_id	: AuthenticAMD
model name	: AMD Ryzen 7 7700X 8-Core Processor
flags		: fpu vme de pse tsc msr pae mce cx8 apic sep svm
)";

const QByteArray VM_CPUINFO = R"(processor	: 0
vendor_id	: AuthenticAMD
cpu family	: 25
model name	: AMD EPYC-Milan Processor
flags		: fpu vme de pse tsc msr pae mce cx8 apic sep mtrr pge mca cmov pat pse36 clflush mmx fxsr sse sse2 syscall nx mmxext fxsr_opt pdpe1gb rdtscp lm rep_good nopl cpuid extd_apicid tsc_known_freq pni pclmulqdq ssse3 fma cx16 pcid sse4_1 sse4_2 x2apic movbe popcnt tsc_deadline_timer aes xsave avx f16c rdrand hypervisor lahf_lm cmp_legacy
)";

const QByteArray MEMINFO = R"(MemTotal:       32562148 kB
MemFree:        20410084 kB
MemAvailable:   27123456 kB
Buffers:          123456 kB
)";

// A fake PCI device under <root>/bus/pci/devices/<slot>. An empty driver means no driver link.
void
addPciDevice( const QString& root,
              const QString& slot,
              const QByteArray& pciClass,
              const QByteArray& vendor,
              const QByteArray& device,
              const QString& driver,
              bool bootVga )
{
    const auto dir = root + "/bus/pci/devices/" + slot;
    writeFile( dir + "/class", pciClass + "\n" );
    writeFile( dir + "/vendor", vendor + "\n" );
    writeFile( dir + "/device", device + "\n" );
    // Real sysfs only has boot_vga on VGA-class devices; write it for those only.
    if ( pciClass.startsWith( "0x0300" ) )
    {
        writeFile( dir + "/boot_vga", bootVga ? "1\n" : "0\n" );
    }
    if ( !driver.isEmpty() )
    {
        REQUIRE( QDir().mkpath( root + "/bus/pci/drivers/" + driver ) );
        REQUIRE( QFile::link( "../../../../bus/pci/drivers/" + driver, dir + "/driver" ) );
    }
}

void
writeDmi( const QString& root,
          const QByteArray& sysVendor,
          const QByteArray& productName,
          const QByteArray& boardVendor )
{
    writeFile( root + "/class/dmi/id/sys_vendor", sysVendor + "\n" );
    writeFile( root + "/class/dmi/id/product_name", productName + "\n" );
    writeFile( root + "/class/dmi/id/board_vendor", boardVendor + "\n" );
}

// A fake machine: proc/, sys/ and the fixture pci.ids, all inside a temporary directory.
struct FakeMachine
{
    QTemporaryDir dir;
    Hardware::Roots roots;

    FakeMachine()
    {
        REQUIRE( dir.isValid() );
        roots.procRoot = dir.filePath( "proc" );
        roots.sysRoot = dir.filePath( "sys" );
        roots.pciIdsPaths = { dir.filePath( "missing/pci.ids" ), PCI_IDS };
        roots.pacmanDbPath = dir.filePath( "var/lib/pacman" );
        roots.pacmanConf = dir.filePath( "etc/pacman.conf" );
        roots.modulesDir = dir.filePath( "usr/lib/modules" );
        writeFile( roots.procRoot + "/meminfo", MEMINFO );
        // A non-display device every machine has: it must never show up as a GPU.
        addPciDevice( roots.sysRoot, "0000:00:00.0", "0x060000", "0x8086", "0x4621", { }, false );
        addPciDevice( roots.sysRoot, "0000:00:14.0", "0x0c0330", "0x8086", "0x51ed", "xhci_hcd", false );
    }
};

Hardware::PciName
lookup( std::uint16_t vendor, std::uint16_t device )
{
    QFile file( PCI_IDS );
    REQUIRE( file.open( QIODevice::ReadOnly ) );
    return Hardware::lookupPciName( file, vendor, device );
}

}  // namespace

// ---- Parsers ----

TEST_CASE( "parseCpuInfo reads an Intel laptop's cpuinfo", "[hardware][cpu]" )
{
    const auto info = Hardware::parseCpuInfo( QString::fromUtf8( INTEL_CPUINFO ) );
    CHECK( info.cpu.vendor == CpuVendor::Intel );
    CHECK( info.cpu.vendorId == "GenuineIntel" );
    CHECK( info.cpu.model == "12th Gen Intel(R) Core(TM) i7-1260P" );
    CHECK( info.cpu.threads == 4 );
    CHECK_FALSE( info.hypervisor );
}

TEST_CASE( "parseCpuInfo reads an AMD desktop's cpuinfo", "[hardware][cpu]" )
{
    const auto info = Hardware::parseCpuInfo( QString::fromUtf8( AMD_CPUINFO ) );
    CHECK( info.cpu.vendor == CpuVendor::Amd );
    CHECK( info.cpu.model == "AMD Ryzen 7 7700X 8-Core Processor" );
    CHECK( info.cpu.threads == 2 );
    CHECK_FALSE( info.hypervisor );
}

TEST_CASE( "parseCpuInfo sees the hypervisor flag in a VM", "[hardware][cpu]" )
{
    const auto info = Hardware::parseCpuInfo( QString::fromUtf8( VM_CPUINFO ) );
    CHECK( info.cpu.vendor == CpuVendor::Amd );
    CHECK( info.cpu.threads == 1 );
    CHECK( info.hypervisor );
}

TEST_CASE( "parseCpuInfo leaves unknown and missing fields at their defaults", "[hardware][cpu]" )
{
    CHECK( Hardware::parseCpuInfo( { } ).cpu.threads == 0 );
    CHECK( Hardware::parseCpuInfo( { } ).cpu.vendor == CpuVendor::Unknown );

    // aarch64: no vendor_id or model name, "Features" instead of "flags".
    const auto arm = Hardware::parseCpuInfo( "processor\t: 0\nBogoMIPS\t: 48.00\nFeatures\t: fp asimd\n\n"
                                             "processor\t: 1\nBogoMIPS\t: 48.00\n" );
    CHECK( arm.cpu.threads == 2 );
    CHECK( arm.cpu.vendor == CpuVendor::Unknown );
    CHECK( arm.cpu.model.isEmpty() );

    CHECK( Hardware::cpuVendorFromId( "HygonGenuine" ) == CpuVendor::Unknown );
    // A flag that merely contains the word is not the flag.
    CHECK_FALSE( Hardware::parseCpuInfo( "flags\t: fpu not_hypervisor\n" ).hypervisor );
}

TEST_CASE( "parseMemTotalKiB reads MemTotal", "[hardware][memory]" )
{
    CHECK( Hardware::parseMemTotalKiB( QString::fromUtf8( MEMINFO ) ) == 32562148 );
    CHECK( Hardware::parseMemTotalKiB( "MemFree: 12 kB\n" ) == 0 );
    CHECK( Hardware::parseMemTotalKiB( { } ) == 0 );
    CHECK( Hardware::parseMemTotalKiB( "MemTotal: lots kB\n" ) == 0 );
}

TEST_CASE( "formatMemory shows GiB with one decimal", "[hardware][memory]" )
{
    CHECK( Hardware::formatMemory( 32562148 ) == "31.1 GiB" );
    CHECK( Hardware::formatMemory( 16ull * 1024 * 1024 ) == "16.0 GiB" );
    CHECK( Hardware::formatMemory( 0 ) == "0.0 GiB" );
}

// ---- pci.ids ----

TEST_CASE( "lookupPciName finds vendor and device names", "[hardware][pciids]" )
{
    const auto rtx = lookup( 0x10de, 0x2684 );
    CHECK( rtx.vendor == "NVIDIA Corporation" );
    CHECK( rtx.device == "AD102 [GeForce RTX 4090]" );

    // The device line after a comment and a subsystem line is still found.
    CHECK( lookup( 0x10de, 0x28e1 ).device == "AD107M [GeForce RTX 4050 Max-Q / Mobile]" );
    // Just before the last vendor in the list.
    CHECK( lookup( 0x8086, 0xa7a0 ).device == "Raptor Lake-P [Iris Xe Graphics]" );
    CHECK( lookup( 0x1002, 0x7480 ).vendor == "Advanced Micro Devices, Inc. [AMD/ATI]" );
    // The same device id under another vendor is not a match.
    CHECK( lookup( 0x1af4, 0x1050 ).device == "Virtio 1.0 GPU" );
}

TEST_CASE( "lookupPciName returns what it found when a device or vendor is missing", "[hardware][pciids]" )
{
    const auto unknownDevice = lookup( 0x8086, 0x9999 );
    CHECK( unknownDevice.vendor == "Intel Corporation" );
    CHECK( unknownDevice.device.isEmpty() );

    // 0x2422 appears only as a subsystem id under 1002:7480; it is not a device.
    CHECK( lookup( 0x1002, 0x2422 ).device.isEmpty() );

    const auto unknownVendor = lookup( 0x1234, 0x1111 );
    CHECK( unknownVendor.vendor.isEmpty() );
    CHECK( unknownVendor.device.isEmpty() );

    // Class lines ("\t00  VGA compatible controller") are not devices of the last vendor.
    CHECK( lookup( 0xffff, 0x0000 ).vendor.isEmpty() );

    QBuffer empty;
    REQUIRE( empty.open( QIODevice::ReadOnly ) );
    CHECK( Hardware::lookupPciName( empty, 0x10de, 0x2684 ).vendor.isEmpty() );

    CHECK( Hardware::lookupPciName( QStringList { "/nonexistent/pci.ids" }, 0x10de, 0x2684 ).vendor.isEmpty() );
    CHECK( Hardware::lookupPciName( QStringList { "/nonexistent/pci.ids", PCI_IDS }, 0x10de, 0x2684 ).device
           == "AD102 [GeForce RTX 4090]" );
}

TEST_CASE( "gpuDisplayName prefers pci.ids and falls back to ids", "[hardware][pciids]" )
{
    CHECK( Hardware::gpuDisplayName( { "NVIDIA Corporation", "AD102 [GeForce RTX 4090]" }, 0x10de, 0x2684 )
           == "NVIDIA Corporation AD102 [GeForce RTX 4090]" );
    CHECK( Hardware::gpuDisplayName( { }, 0x10de, 0x2fff ) == "NVIDIA device 0x2fff" );
    CHECK( Hardware::gpuDisplayName( { }, 0x1002, 0x00ab ) == "AMD device 0x00ab" );
    CHECK( Hardware::gpuDisplayName( { "Intel Corporation", { } }, 0x8086, 0x9999 )
           == "Intel Corporation device 0x9999" );
    CHECK( Hardware::gpuDisplayName( { }, 0x1234, 0x1111 ) == "Vendor 0x1234 device 0x1111" );
}

// ---- GPUs from sysfs ----

TEST_CASE( "readGpus finds both GPUs of an Intel + NVIDIA laptop, boot GPU first", "[hardware][gpu]" )
{
    FakeMachine machine;
    addPciDevice( machine.roots.sysRoot, "0000:01:00.0", "0x030200", "0x10de", "0x28e0", "nvidia", false );
    addPciDevice( machine.roots.sysRoot, "0000:00:02.0", "0x030000", "0x8086", "0x46a6", "i915", true );

    const auto gpus = Hardware::readGpus( machine.roots );
    REQUIRE( gpus.size() == 2 );

    CHECK( gpus[ 0 ].vendor == GpuVendor::Intel );
    CHECK( gpus[ 0 ].vendorId == 0x8086 );
    CHECK( gpus[ 0 ].deviceId == 0x46a6 );
    CHECK( gpus[ 0 ].pciSlot == "0000:00:02.0" );
    CHECK( gpus[ 0 ].name == "Intel Corporation Alder Lake-P GT2 [Iris Xe Graphics]" );
    CHECK( gpus[ 0 ].kernelDriver == "i915" );
    CHECK( gpus[ 0 ].bootVga );

    CHECK( gpus[ 1 ].vendor == GpuVendor::Nvidia );
    CHECK( gpus[ 1 ].deviceId == 0x28e0 );
    CHECK( gpus[ 1 ].name == "NVIDIA Corporation AD107M [GeForce RTX 4060 Max-Q / Mobile]" );
    CHECK( gpus[ 1 ].kernelDriver == "nvidia" );
    CHECK_FALSE( gpus[ 1 ].bootVga );
}

TEST_CASE( "readGpus sorts by slot when no GPU is the boot GPU, and reports unbound GPUs", "[hardware][gpu]" )
{
    FakeMachine machine;
    addPciDevice( machine.roots.sysRoot, "0000:03:00.0", "0x030000", "0x1002", "0x7480", { }, false );
    addPciDevice( machine.roots.sysRoot, "0000:00:08.0", "0x038000", "0x1002", "0x1681", "amdgpu", false );

    const auto gpus = Hardware::readGpus( machine.roots );
    REQUIRE( gpus.size() == 2 );
    CHECK( gpus[ 0 ].pciSlot == "0000:00:08.0" );
    CHECK( gpus[ 1 ].pciSlot == "0000:03:00.0" );
    CHECK( gpus[ 1 ].kernelDriver.isEmpty() );
}

TEST_CASE( "readGpus without a pci.ids still names GPUs", "[hardware][gpu]" )
{
    FakeMachine machine;
    machine.roots.pciIdsPaths = { machine.dir.filePath( "nothing-here" ) };
    addPciDevice( machine.roots.sysRoot, "0000:01:00.0", "0x030000", "0x10de", "0x2684", "nouveau", true );
    const auto gpus = Hardware::readGpus( machine.roots );
    REQUIRE( gpus.size() == 1 );
    CHECK( gpus[ 0 ].name == "NVIDIA device 0x2684" );
}

TEST_CASE( "readGpus on a machine without /sys finds nothing", "[hardware][gpu]" )
{
    Hardware::Roots roots;
    roots.sysRoot = "/nonexistent/sys";
    CHECK( Hardware::readGpus( roots ).isEmpty() );
}

// ---- Whole machines ----

TEST_CASE( "detect: Intel + NVIDIA laptop on bare metal", "[hardware][detect]" )
{
    FakeMachine fake;
    writeFile( fake.roots.procRoot + "/cpuinfo", INTEL_CPUINFO );
    writeDmi( fake.roots.sysRoot, "ASUSTeK COMPUTER INC.", "ROG Zephyrus G14", "ASUSTeK COMPUTER INC." );
    addPciDevice( fake.roots.sysRoot, "0000:00:02.0", "0x030000", "0x8086", "0x46a6", "i915", true );
    addPciDevice( fake.roots.sysRoot, "0000:01:00.0", "0x030200", "0x10de", "0x28e0", "nvidia", false );

    const auto machine = Hardware::detect( fake.roots );
    CHECK( machine.cpu.vendor == CpuVendor::Intel );
    CHECK( machine.cpu.threads == 4 );
    CHECK( machine.memoryKiB == 32562148 );
    CHECK( machine.gpus.size() == 2 );
    CHECK( machine.virtualization == Virtualization::None );
    CHECK( machine.virtualizationName.isEmpty() );
    CHECK( Hardware::hasHybridGraphics( machine ) );
}

TEST_CASE( "detect: AMD desktop with one AMD GPU", "[hardware][detect]" )
{
    FakeMachine fake;
    writeFile( fake.roots.procRoot + "/cpuinfo", AMD_CPUINFO );
    writeDmi(
        fake.roots.sysRoot, "Micro-Star International Co., Ltd.", "MS-7E26", "Micro-Star International Co., Ltd." );
    addPciDevice( fake.roots.sysRoot, "0000:03:00.0", "0x030000", "0x1002", "0x7480", "amdgpu", true );

    const auto machine = Hardware::detect( fake.roots );
    CHECK( machine.cpu.vendor == CpuVendor::Amd );
    REQUIRE( machine.gpus.size() == 1 );
    CHECK( machine.gpus[ 0 ].vendor == GpuVendor::Amd );
    CHECK( machine.gpus[ 0 ].kernelDriver == "amdgpu" );
    CHECK( machine.virtualization == Virtualization::None );
    CHECK_FALSE( Hardware::hasHybridGraphics( machine ) );
}

TEST_CASE( "detect: QEMU/KVM guest with a virtio GPU", "[hardware][detect]" )
{
    FakeMachine fake;
    writeFile( fake.roots.procRoot + "/cpuinfo", VM_CPUINFO );
    writeDmi( fake.roots.sysRoot, "QEMU", "Standard PC (Q35 + ICH9, 2009)", "" );
    addPciDevice( fake.roots.sysRoot, "0000:00:01.0", "0x030000", "0x1af4", "0x1050", "virtio-pci", true );

    const auto machine = Hardware::detect( fake.roots );
    CHECK( machine.virtualization == Virtualization::Kvm );
    CHECK( machine.virtualizationName == "kvm" );
    REQUIRE( machine.gpus.size() == 1 );
    CHECK( machine.gpus[ 0 ].vendor == GpuVendor::Other );
    CHECK( machine.gpus[ 0 ].name == "Red Hat, Inc. Virtio 1.0 GPU" );
}

TEST_CASE( "detect: QEMU guest with the standard VGA, not in pci.ids", "[hardware][detect]" )
{
    FakeMachine fake;
    writeFile( fake.roots.procRoot + "/cpuinfo", VM_CPUINFO );
    writeDmi( fake.roots.sysRoot, "QEMU", "Standard PC (i440FX + PIIX, 1996)", "" );
    addPciDevice( fake.roots.sysRoot, "0000:00:02.0", "0x030000", "0x1234", "0x1111", "bochs-drm", true );

    const auto machine = Hardware::detect( fake.roots );
    CHECK( machine.virtualization == Virtualization::Kvm );
    REQUIRE( machine.gpus.size() == 1 );
    CHECK( machine.gpus[ 0 ].name == "Vendor 0x1234 device 0x1111" );
    CHECK( machine.gpus[ 0 ].kernelDriver == "bochs-drm" );
}

TEST_CASE( "detect: VirtualBox guest", "[hardware][detect]" )
{
    FakeMachine fake;
    writeFile( fake.roots.procRoot + "/cpuinfo", VM_CPUINFO );
    writeDmi( fake.roots.sysRoot, "innotek GmbH", "VirtualBox", "Oracle Corporation" );
    addPciDevice( fake.roots.sysRoot, "0000:00:02.0", "0x030000", "0x80ee", "0xbeef", "vboxvideo", true );

    const auto machine = Hardware::detect( fake.roots );
    CHECK( machine.virtualization == Virtualization::VirtualBox );
    CHECK( machine.virtualizationName == "oracle" );
    REQUIRE( machine.gpus.size() == 1 );
    CHECK( machine.gpus[ 0 ].name == "InnoTek Systemberatung GmbH VirtualBox Graphics Adapter" );
}

TEST_CASE( "detect on an empty tree returns an empty machine", "[hardware][detect]" )
{
    QTemporaryDir dir;
    REQUIRE( dir.isValid() );
    Hardware::Roots roots;
    roots.procRoot = dir.filePath( "proc" );
    roots.sysRoot = dir.filePath( "sys" );
    roots.pciIdsPaths = { };
    const auto machine = Hardware::detect( roots );
    CHECK( machine.cpu.threads == 0 );
    CHECK( machine.memoryKiB == 0 );
    CHECK( machine.gpus.isEmpty() );
    CHECK( machine.virtualization == Virtualization::None );
}

TEST_CASE( "classifyVirtualization maps DMI vendors to systemd-detect-virt names", "[hardware][virt]" )
{
    using Hardware::classifyVirtualization;
    const auto check = []( const Hardware::DmiInfo& dmi, bool flag, Virtualization kind, const char* name )
    {
        const auto result = classifyVirtualization( dmi, flag, { } );
        CHECK( result.kind == kind );
        CHECK( result.name == name );
    };
    check( { "QEMU", "Standard PC (Q35 + ICH9, 2009)", "" }, true, Virtualization::Kvm, "kvm" );
    check( { "Red Hat", "KVM", "Red Hat" }, true, Virtualization::Kvm, "kvm" );
    check( { "oVirt", "oVirt Node", "" }, true, Virtualization::Kvm, "kvm" );
    check( { "OpenStack Foundation", "OpenStack Nova", "" }, true, Virtualization::Kvm, "kvm" );
    check( { "innotek GmbH", "VirtualBox", "Oracle Corporation" }, true, Virtualization::VirtualBox, "oracle" );
    check( { "VMware, Inc.", "VMware Virtual Platform", "Intel Corporation" }, true, Virtualization::VMware, "vmware" );
    check( { "Microsoft Corporation", "Virtual Machine", "Microsoft Corporation" },
           true,
           Virtualization::HyperV,
           "microsoft" );
    check( { "Parallels Software International Inc.", "Parallels Virtual Platform", "" },
           true,
           Virtualization::Other,
           "parallels" );
    check( { "Amazon EC2", "m5.large", "Amazon EC2" }, true, Virtualization::Other, "amazon" );
    check( { "Some Vendor", "Some Product", "" }, true, Virtualization::Other, "vm-other" );

    // Bare metal, including vendors that also sell VMs or bare-metal cloud machines.
    check( { "Microsoft Corporation", "Surface Laptop 5", "Microsoft Corporation" }, false, Virtualization::None, "" );
    check( { "Oracle Corporation", "SUN SERVER X4-2", "Oracle Corporation" }, false, Virtualization::None, "" );
    check( { "Amazon EC2", "m5.metal", "Amazon EC2" }, false, Virtualization::None, "" );
    check( { "LENOVO", "21CB", "LENOVO" }, false, Virtualization::None, "" );
    check( { }, false, Virtualization::None, "" );

    CHECK( classifyVirtualization( { }, true, "xen\n" ).name == "xen" );
}

// ---- System state ----

TEST_CASE( "packageNameFromDbEntry strips pkgver and pkgrel", "[hardware][pacman]" )
{
    using Hardware::packageNameFromDbEntry;
    CHECK( packageNameFromDbEntry( "nvidia-open-620.85.02-3" ) == "nvidia-open" );
    CHECK( packageNameFromDbEntry( "lib32-nvidia-utils-620.85.02-1" ) == "lib32-nvidia-utils" );
    CHECK( packageNameFromDbEntry( "amd-ucode-20251210-1" ) == "amd-ucode" );
    CHECK( packageNameFromDbEntry( "linux-firmware-20251111.abcd-1" ) == "linux-firmware" );
    CHECK( packageNameFromDbEntry( "xf86-video-intel-1:2.99.917+939+g4a64400e-1" ) == "xf86-video-intel" );
    CHECK( packageNameFromDbEntry( "linux-6.18.1.arch1-1" ) == "linux" );
    CHECK( packageNameFromDbEntry( "mesa-1:25.3.1-1.1" ) == "mesa" );
    CHECK( packageNameFromDbEntry( "bash" ).isEmpty() );
    CHECK( packageNameFromDbEntry( "bash-5.3" ).isEmpty() );
    CHECK( packageNameFromDbEntry( "-1-1" ).isEmpty() );
}

TEST_CASE( "enabledRepositories ignores commented sections and options", "[hardware][pacman]" )
{
    const QString conf = R"(#
# /etc/pacman.conf
#
[options]
HoldPkg     = pacman glibc
Architecture = auto
#[core-testing]
#Include = /etc/pacman.d/mirrorlist

[core]
Include = /etc/pacman.d/mirrorlist

  [extra]   # inline comment
Include = /etc/pacman.d/mirrorlist

# [multilib-testing]
#Include = /etc/pacman.d/mirrorlist

[multilib]
#Include = /etc/pacman.d/mirrorlist

#[chaotic-aur]
#Include = /etc/pacman.d/chaotic-mirrorlist

[alg-repo]
SigLevel = Optional TrustAll
Server = https://arch-linux-gui.github.io/$repo/$arch

[]
)";
    CHECK( Hardware::enabledRepositories( conf ) == QStringList { "core", "extra", "multilib", "alg-repo" } );
    CHECK( Hardware::enabledRepositories( { } ).isEmpty() );
}

TEST_CASE( "readSystemState reads packages, kernels and repositories", "[hardware][pacman]" )
{
    FakeMachine fake;
    const auto local = fake.roots.pacmanDbPath + "/local/";
    for ( const auto* entry : { "nvidia-open-620.85.02-3",
                                "lib32-nvidia-utils-620.85.02-1",
                                "amd-ucode-20251210-1",
                                "linux-firmware-20251111.abcd-1",
                                "xf86-video-intel-1:2.99.917+939+g4a64400e-1",
                                "linux-6.18.1.arch1-1",
                                "linux-lts-6.12.60-1" } )
    {
        writeFile( local + entry + "/desc", "%NAME%\n" );
    }
    writeFile( local + "ALPM_DB_VERSION", "9\n" );

    const auto modules = fake.roots.modulesDir + "/";
    writeFile( modules + "6.18.1-arch1-1/pkgbase", "linux\n" );
    writeFile( modules + "6.12.60-1-lts/pkgbase", "linux-lts\n" );
    writeFile( modules + "6.17.9-zen1-1-zen/pkgbase", "linux-zen\n" );
    // A leftover directory from an old kernel (only DKMS modules remain): no pkgbase.
    REQUIRE( QDir().mkpath( modules + "6.16.0-arch1-1/updates/dkms" ) );
    // Two module trees from the same package (e.g. during an upgrade) count once.
    writeFile( modules + "6.18.2-arch1-1/pkgbase", "linux" );

    writeFile( fake.roots.pacmanConf, "[options]\n[core]\n[extra]\n#[multilib]\n[chaotic-aur]\n" );

    const auto state = Hardware::readSystemState( fake.roots );
    CHECK( state.installedPackages
           == QSet< QString > { "nvidia-open",
                                "lib32-nvidia-utils",
                                "amd-ucode",
                                "linux-firmware",
                                "xf86-video-intel",
                                "linux",
                                "linux-lts" } );
    CHECK( state.kernels == QStringList { "linux", "linux-lts", "linux-zen" } );
    CHECK_FALSE( state.multilibEnabled );
    CHECK( state.chaoticAurEnabled );
}

TEST_CASE( "readSystemState on an empty tree is empty", "[hardware][pacman]" )
{
    Hardware::Roots roots;
    roots.pacmanDbPath = "/nonexistent/pacman";
    roots.pacmanConf = "/nonexistent/pacman.conf";
    roots.modulesDir = "/nonexistent/modules";
    const auto state = Hardware::readSystemState( roots );
    CHECK( state.installedPackages.isEmpty() );
    CHECK( state.kernels.isEmpty() );
    CHECK_FALSE( state.multilibEnabled );
    CHECK_FALSE( state.chaoticAurEnabled );
}

// ---- Helpers ----

TEST_CASE( "hasHybridGraphics needs NVIDIA plus Intel or AMD", "[hardware][helpers]" )
{
    const auto machineWith = []( std::initializer_list< GpuVendor > vendors )
    {
        HardwareInfo::Machine machine;
        for ( const auto vendor : vendors )
        {
            HardwareInfo::Gpu gpu;
            gpu.vendor = vendor;
            machine.gpus.append( gpu );
        }
        return machine;
    };
    CHECK( Hardware::hasHybridGraphics( machineWith( { GpuVendor::Intel, GpuVendor::Nvidia } ) ) );
    CHECK( Hardware::hasHybridGraphics( machineWith( { GpuVendor::Amd, GpuVendor::Nvidia } ) ) );
    CHECK_FALSE( Hardware::hasHybridGraphics( machineWith( { GpuVendor::Nvidia } ) ) );
    CHECK_FALSE( Hardware::hasHybridGraphics( machineWith( { GpuVendor::Nvidia, GpuVendor::Nvidia } ) ) );
    CHECK_FALSE( Hardware::hasHybridGraphics( machineWith( { GpuVendor::Intel, GpuVendor::Amd } ) ) );
    CHECK_FALSE( Hardware::hasHybridGraphics( machineWith( { GpuVendor::Nvidia, GpuVendor::Other } ) ) );
    CHECK_FALSE( Hardware::hasHybridGraphics( machineWith( { } ) ) );
}

TEST_CASE( "summaryText lists the hardware and system state", "[hardware][helpers]" )
{
    HardwareInfo::Machine machine;
    machine.cpu = { CpuVendor::Intel, "GenuineIntel", "12th Gen Intel(R) Core(TM) i7-1260P", 16 };
    HardwareInfo::Gpu intel;
    intel.vendor = GpuVendor::Intel;
    intel.vendorId = 0x8086;
    intel.deviceId = 0x46a6;
    intel.pciSlot = "0000:00:02.0";
    intel.name = "Intel Corporation Alder Lake-P GT2 [Iris Xe Graphics]";
    intel.kernelDriver = "i915";
    intel.bootVga = true;
    HardwareInfo::Gpu nvidia;
    nvidia.vendor = GpuVendor::Nvidia;
    nvidia.vendorId = 0x10de;
    nvidia.deviceId = 0x28e0;
    nvidia.pciSlot = "0000:01:00.0";
    nvidia.name = "NVIDIA Corporation AD107M [GeForce RTX 4060 Max-Q / Mobile]";
    machine.gpus = { intel, nvidia };
    machine.memoryKiB = 32562148;

    HardwareInfo::SystemState state;
    state.kernels = { "linux", "linux-lts" };
    state.multilibEnabled = true;

    // The test binary has no QCoreApplication, so there is no version line.
    CHECK( Hardware::summaryText( machine, state )
           == "CPU: 12th Gen Intel(R) Core(TM) i7-1260P (Intel GenuineIntel, 16 threads)\n"
              "GPU 1: Intel Corporation Alder Lake-P GT2 [Iris Xe Graphics] [8086:46a6] at 0000:00:02.0, driver i915, "
              "boot GPU\n"
              "GPU 2: NVIDIA Corporation AD107M [GeForce RTX 4060 Max-Q / Mobile] [10de:28e0] at 0000:01:00.0, no "
              "driver\n"
              "Hybrid graphics: yes\n"
              "Memory: 31.1 GiB\n"
              "Virtualization: none\n"
              "Kernels: linux, linux-lts\n"
              "multilib: enabled\n"
              "chaotic-aur: disabled\n" );

    HardwareInfo::Machine vm;
    vm.virtualization = Virtualization::Kvm;
    vm.virtualizationName = "kvm";
    const auto vmText = Hardware::summaryText( vm, { } );
    CHECK( vmText.contains( "CPU: unknown model (unknown, 0 threads)\n" ) );
    CHECK( vmText.contains( "GPU: none found\n" ) );
    CHECK( vmText.contains( "Virtualization: kvm\n" ) );
    CHECK( vmText.contains( "Kernels: none found\n" ) );
}
