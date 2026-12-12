#ifndef DRIVERPACKAGES_H
#define DRIVERPACKAGES_H

// Every package the Hardware and Drivers page may install or remove, and every systemd unit it
// may enable. Plain C++ with no Qt, so archer-helper (root) can include it: the helper refuses
// any name not listed here, and DriverPlan (the GUI side) only ever emits names from these lists.
// Each name was checked with `pacman -Si` against core, extra, multilib and chaotic-aur in
// December 2026; the unit names come from the packages' file lists.

#include <algorithm>
#include <array>
#include <string_view>

namespace DriverPackages
{

// clang-format off
inline constexpr auto kPackages = std::to_array< std::string_view >( {
    // CPU microcode
    "intel-ucode",
    "amd-ucode",

    // NVIDIA, current driver (Turing and newer): open kernel modules
    "nvidia-open",       // prebuilt for linux
    "nvidia-open-lts",   // prebuilt for linux-lts
    "nvidia-open-dkms",  // any other kernel
    "nvidia-utils",
    "lib32-nvidia-utils",
    "nvidia-settings",

    // NVIDIA 580.xx legacy branch (Maxwell, Pascal, Volta), chaotic-aur
    "nvidia-580xx-dkms",
    "nvidia-580xx-utils",
    "lib32-nvidia-580xx-utils",
    "nvidia-580xx-settings",

    // NVIDIA 470.xx legacy branch (Kepler), chaotic-aur
    "nvidia-470xx-dkms",
    "nvidia-470xx-utils",
    "lib32-nvidia-470xx-utils",
    "nvidia-470xx-settings",

    // NVIDIA hybrid graphics (prime-run)
    "nvidia-prime",

    // Kernel headers, for DKMS modules (Arch's official kernels)
    "linux-headers",
    "linux-lts-headers",
    "linux-zen-headers",
    "linux-hardened-headers",
    "linux-rt-headers",
    "linux-rt-lts-headers",

    // Mesa (AMD and Intel). VA-API is part of mesa itself since 24.2.7 (no libva-mesa-driver).
    "mesa",
    "lib32-mesa",
    "vulkan-radeon",
    "lib32-vulkan-radeon",
    "vulkan-intel",
    "lib32-vulkan-intel",
    "intel-media-driver",  // VA-API, Broadwell and newer
    "libva-intel-driver",  // VA-API, before Broadwell
    "xf86-video-intel",    // only ever removed

    // Virtual machine guest tools
    "qemu-guest-agent",
    "spice-vdagent",
    "virtualbox-guest-utils",
    "open-vm-tools",
    "hyperv",
} );

// qemu-guest-agent and spice-vdagent need no enabling: udev starts them when the VM has the
// matching virtio port.
inline constexpr auto kServices = std::to_array< std::string_view >( {
    "vboxservice.service",           // virtualbox-guest-utils
    "vmtoolsd.service",              // open-vm-tools
    "vmware-vmblock-fuse.service",   // open-vm-tools
    "hv_kvp_daemon.service",         // hyperv
    "hv_vss_daemon.service",         // hyperv
} );
// clang-format on

[[nodiscard]] constexpr bool
isDriverPackage( std::string_view name )
{
    return std::find( kPackages.begin(), kPackages.end(), name ) != kPackages.end();
}

[[nodiscard]] constexpr bool
isDriverService( std::string_view name )
{
    return std::find( kServices.begin(), kServices.end(), name ) != kServices.end();
}

}  // namespace DriverPackages

#endif  // DRIVERPACKAGES_H
