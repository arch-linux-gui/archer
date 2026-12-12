#ifndef DRIVERPLAN_H
#define DRIVERPLAN_H

#include "utils/HardwareInfo.h"

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include <cstdint>

// Turns what Hardware::detect() found into driver packages to install or remove. Pure: no
// system access, so every rule is tested with hand-built Machines. Every package and service
// name it emits is in helper/DriverPackages.h, the allowlist archer-helper enforces.
namespace DriverPlan
{

enum class Category
{
    Microcode,
    Graphics,
    HybridGraphics,
    VirtualMachine,
};

enum class Kind
{
    Install,
    Remove,
};

struct Item
{
    QString id;  // stable key, e.g. "microcode-intel", "nvidia-580xx"; for the UI and tests
    Category category = Category::Graphics;
    Kind kind = Kind::Install;
    QString title;  // short, translated
    QString reason;  // plain-language explanation, translated
    QString note;  // why the item can't be applied right now (installable == false); empty otherwise

    // Install: every package of the item (install with --needed). Remove: the installed
    // packages to remove, together in one transaction.
    QStringList packages;
    // Install only: installed packages that conflict with `packages` (another NVIDIA driver
    // branch) and must be removed in the same operation, or pacman refuses the install.
    QStringList replaces;
    QStringList services;  // systemd units to enable after installing

    bool recommended = false;  // pre-checked in the UI
    bool needsChaoticAur = false;  // some packages come from chaotic-aur
    bool installable = true;  // false while a needed repository (chaotic-aur) is disabled
    bool needsReboot = false;  // takes effect after a restart
    bool alreadySatisfied = false;  // nothing to do: shown as "Installed", with no action
};

struct Plan
{
    QList< Item > items;
};

// Which NVIDIA driver branch supports a GPU, from NVIDIA's own supported-GPU list
// (NvidiaGenerations.inc).
enum class NvidiaBranch
{
    Unknown,  // not in NVIDIA's list and too old to assume it is new
    Unsupported,  // 390.xx and older branches (Fermi and before): no packaged driver, use nouveau
    Legacy470,  // Kepler
    Legacy580,  // Maxwell, Pascal, Volta
    Current,  // Turing and newer: nvidia-open
};

[[nodiscard]] NvidiaBranch nvidiaBranch( std::uint16_t deviceId );

// Intel GPUs before Broadwell (Gen 7.5 and older) use libva-intel-driver for VA-API; newer ones
// intel-media-driver.
[[nodiscard]] bool isPreBroadwellIntel( std::uint16_t deviceId );

[[nodiscard]] Plan recommend( const HardwareInfo::Machine& machine, const HardwareInfo::SystemState& state );

// What applying a set of items asks archer-helper to do, deduplicated, in item order. Items that
// are alreadySatisfied or not installable contribute nothing.
struct Changes
{
    QStringList install;  // Install items' packages
    QStringList remove;  // Remove items' packages, then Install items' `replaces`
    QStringList enable;  // Install items' services

    [[nodiscard]] bool isEmpty() const { return install.isEmpty() && remove.isEmpty(); }
};

[[nodiscard]] Changes changes( const QList< Item >& items );

// archer-helper's arguments for applying items: "install-drivers" followed by --remove, --install
// and --enable options, one per name (see HelperProtocol.h). Empty if there is nothing to install
// or remove.
[[nodiscard]] QStringList helperArgs( const QList< Item >& items );

// True if any item installs or removes processor microcode (the helper then regenerates
// GRUB's configuration).
[[nodiscard]] bool touchesMicrocode( const Changes& changes );

// Every package recommend() may look at in SystemState::installedPackages: ask pacman about
// these. The whole allowlist, so nothing the plan could install or remove is missed.
[[nodiscard]] QSet< QString > candidatePackages();

}  // namespace DriverPlan

#endif  // DRIVERPLAN_H
