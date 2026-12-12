#ifndef DRIVERPLAN_H
#define DRIVERPLAN_H

#include "utils/HardwareInfo.h"

#include <QList>
#include <QString>
#include <QStringList>

#include <cstdint>

// What the Hardware and Drivers page tells the user about drivers, from what Hardware::detect()
// and readSystemState() found: for each GPU the driver in use and the driver packages installed,
// and the packages the user may choose to install (Explorer installs them; archer never installs
// or removes a package). Nothing is recommended or pre-selected, and nothing is ever removed.
// Pure: no system access, so every rule is tested with hand-built Machines.
namespace DriverPlan
{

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

// The kernel driver's name with a plain description, e.g. "nouveau (open-source driver)";
// "No driver loaded" when empty. Translated.
[[nodiscard]] QString describeKernelDriver( const QString& kernelDriver );

enum class Category
{
    Microcode,
    Graphics,
    HybridGraphics,
    VirtualMachine,
};

// A set of packages the user may choose to install.
struct Option
{
    QString id;  // stable key, e.g. "microcode-intel", "nvidia-580xx", "vulkan-intel"; for the UI and tests
    Category category = Category::Graphics;
    // Index into Machine::gpus of the GPU the option is for (shown under it); -1 if none.
    qsizetype gpuIndex = -1;
    QString title;  // short, translated
    QString description;  // one plain sentence of what it gives the user, translated
    // Things to know before installing, translated: the Chaotic-AUR repository, a kernel without
    // headers, a service to enable. Often empty.
    QStringList notes;
    QStringList packages;  // every package of the option, in install order

    bool installed = false;  // every package is installed: shown as "Installed", not selectable
    bool needsChaoticAur = false;  // some packages come from the Chaotic-AUR repository
    // False while the option can't be installed: Chaotic-AUR is needed and disabled, or (nvidia-prime)
    // the NVIDIA driver it goes with can't be installed. Always true when installed.
    bool available = true;
    bool needsRestart = false;  // takes effect after a restart

    // The packages of `packages` that are not installed yet, in order.
    QStringList missing;
};

// What is known about one GPU's driver.
struct GpuStatus
{
    QString driverInUse;  // describeKernelDriver() of the bound driver
    // The driver packages for this GPU that are installed (NVIDIA's packages, mesa), in a fixed order.
    QStringList installedPackages;
    // Plain-language sentences, translated: what is installed, installed but not in use, unsupported.
    QStringList notes;
    NvidiaBranch nvidiaBranch = NvidiaBranch::Unknown;  // NVIDIA GPUs only
};

struct Plan
{
    // Processor microcode: shown above the microcode option (if any), e.g. "Unknown processor
    // vendor" or that virtual machines don't load microcode. Empty when there is nothing to say.
    QString microcodeNote;
    QList< GpuStatus > gpus;  // one per Machine::gpus entry, same order
    // About graphics, but no single GPU (NVIDIA packages without an NVIDIA card).
    QStringList graphicsNotes;
    QList< Option > options;
};

[[nodiscard]] Plan describe( const HardwareInfo::Machine& machine, const HardwareInfo::SystemState& state );

// The packages to install for the chosen options: each option's missing packages, deduplicated,
// in option order. Installed and unavailable options contribute nothing.
[[nodiscard]] QStringList packagesToInstall( const QList< Option >& chosen );

// Explorer's arguments for installing packages: "--install" followed by the package names,
// deduplicated, in order. Empty when there is nothing to install. `explorer --install <pkg>...`
// opens Explorer's own install confirmation, which resolves conflicts (another NVIDIA driver
// branch) and pending updates.
[[nodiscard]] QStringList explorerInstallArguments( const QStringList& packages );

// Explorer's arguments for opening its Settings tab, where Chaotic-AUR is enabled.
[[nodiscard]] QStringList explorerSettingsArguments();

}  // namespace DriverPlan

#endif  // DRIVERPLAN_H
