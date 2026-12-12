#ifndef HARDWAREINFO_H
#define HARDWAREINFO_H

#include <QSet>
#include <QString>
#include <QStringList>

#include <cstdint>

// What the Hardware and Drivers page knows about the machine. Plain values with no Qt object
// behind them: Hardware::detect() fills them from /proc and /sys, DriverPlan::describe() turns
// them into driver status and packages the user may install, and tests build them by hand.
namespace HardwareInfo
{

enum class CpuVendor
{
    Unknown,
    Intel,
    Amd,
};

struct Cpu
{
    CpuVendor vendor = CpuVendor::Unknown;
    QString vendorId;  // /proc/cpuinfo vendor_id, e.g. "GenuineIntel"
    QString model;  // /proc/cpuinfo "model name"
    int threads = 0;  // logical CPUs (processor entries)
};

enum class GpuVendor
{
    Other,
    Intel,
    Amd,
    Nvidia,
};

struct Gpu
{
    GpuVendor vendor = GpuVendor::Other;
    std::uint16_t vendorId = 0;  // PCI vendor, e.g. 0x10de for NVIDIA
    std::uint16_t deviceId = 0;  // PCI device
    QString pciSlot;  // e.g. "0000:01:00.0"
    QString name;  // from pci.ids when found, else "Vendor device 0x1234"
    QString kernelDriver;  // the bound driver (sysfs "driver" link), e.g. "nvidia"; empty if none
    bool bootVga = false;  // sysfs boot_vga == 1: the GPU the firmware used at boot
};

enum class Virtualization
{
    None,
    Kvm,  // QEMU/KVM, including GNOME Boxes and virt-manager
    VirtualBox,
    VMware,
    HyperV,
    Other,
};

struct Machine
{
    Cpu cpu;
    QList< Gpu > gpus;
    std::uint64_t memoryKiB = 0;  // /proc/meminfo MemTotal
    Virtualization virtualization = Virtualization::None;
    QString virtualizationName;  // as systemd-detect-virt prints it, e.g. "kvm"; empty when None
};

// What is installed and configured, gathered separately from the hardware (pacman -Q, pacman.conf,
// /usr/lib/modules) so DriverPlan can be tested without touching the system.
struct SystemState
{
    QSet< QString > installedPackages;  // every installed package name (DriverPlan picks what it needs)
    QStringList kernels;  // kernel packages installed, e.g. "linux", "linux-lts"
    bool multilibEnabled = false;  // [multilib] enabled in /etc/pacman.conf
    bool chaoticAurEnabled = false;  // [chaotic-aur] enabled in /etc/pacman.conf
};

}  // namespace HardwareInfo

#endif  // HARDWAREINFO_H
