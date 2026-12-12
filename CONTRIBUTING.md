# Contributing to Archer

Contributions are welcome and appreciated! To contribute:

1. **Fork the Repository.**
2. **Create a New Branch** for your feature or bug fix:
   ```bash
   git checkout -b feature/your-feature-name
   ```
3. **Make Your Changes:**
   - Follow modern C++20 best practices
   - Use Qt6 APIs and conventions
   - Ensure code compiles without warnings
   - Test on your desktop environment (KDE, GNOME, or Xfce)
4. **Commit Your Changes** and push your branch:
   ```bash
   git commit -m "Add new feature or fix bug"
   git push -u origin feature/your-feature-name
   ```
5. **Open a Pull Request** describing your changes.

## Project Structure

```
archer/
├── src/
│   ├── main.cpp                  # Entry point: logging, command line, WelcomeWindow
│   ├── WelcomeWindow.cpp/h       # Main window: home page plus a stack of in-window pages
│   ├── dialogs/                  # The in-window pages and their shared chrome
│   │   ├── AboutPage.cpp/h
│   │   ├── HardwarePage.cpp/h    # Hardware and Drivers; detects on a worker, applies via the helper
│   │   ├── MirrorlistPage.cpp/h
│   │   ├── MirrorListParsing.cpp/h   # Pure mirrorlist parsing (unit tested)
│   │   ├── ThemePage.cpp/h       # Theme preset cards; reads/applies themes on a worker
│   │   ├── AppPalette.h          # Light/dark color tokens
│   │   └── PageChrome.h          # "< Back  Title" sub-header
│   ├── helper/                   # archer-helper, the only program run as root (plain C++, no Qt)
│   │   ├── main.cpp              # Runs pacman/reflector/grub-mkconfig/systemctl for a verb
│   │   ├── HelperCommands.cpp/h  # Argument parsing and validation, argv building (unit tested)
│   │   ├── HelperProtocol.h      # Verbs, options and exit codes shared with the GUI
│   │   ├── RefreshDecision.cpp/h # -Syu or -Syyu
│   │   └── DriverPackages.h      # Allowlist of driver packages and units for install-drivers
│   └── utils/                    # Non-GUI logic, free functions and the theme managers
│       ├── Autostart.cpp/h       # Per-user XDG autostart override
│       ├── DriverPlan.cpp/h      # Driver recommendations and install-drivers arguments (pure)
│       ├── Extras.cpp/h          # Desktop/live-ISO detection, Calamares, URLs
│       ├── Hardware.cpp/h        # Reads CPU, GPUs, memory, hypervisor and pacman state from files
│       ├── HardwareInfo.h        # The Machine and SystemState value types
│       ├── NvidiaGenerations.inc # NVIDIA device ID -> driver branch (generated, see below)
│       ├── Logging.cpp/h         # spdlog setup
│       ├── Resolution.cpp/h      # Display settings launcher
│       ├── Themes.cpp/h          # ThemeManager interface, presets, runCommand()
│       ├── themes/               # Per-desktop theme managers: kde, gnome, xfce
│       └── Updates.cpp/h         # System updates
├── tests/
│   ├── unit/                     # Catch2 tests (archer_tests)
│   ├── qt/                       # Qt Test binaries: ProcessRunner, HardwarePage (offscreen)
│   └── fixtures/                 # Files the tests read (kde/*/kdeglobals, hardware/pci.ids)
├── assets/                       # Icons, compiled in as Qt resources
│   └── previews/                 # Theme page screenshots (see below)
├── data/                         # polkit policy template for archer-helper
├── scripts/                      # VERSION bump hook and installer, NVIDIA table generator
├── styles.qss                    # Qt stylesheet template, compiled in as a Qt resource
└── CMakeLists.txt
```

## Theme previews

Each theme preset card shows `:/previews/<desktop>-<preset id>.png` if that resource exists,
for example `kde-alg-dark.png` or `gnome-default-light.png` (`<desktop>` is `kde`, `gnome` or
`xfce`; preset ids are `default-light`, `default-dark`, `alg-light`, `alg-dark`). CMake compiles
in every PNG in `assets/previews/`, so adding one is just dropping the file there and re-running
CMake. Use 16:10 screenshots around 480x300; cards show them at 200x125 (sharp on 2x screens).
A preset without a file keeps the drawn light/dark swatch.

Every preview is a screenshot of its preset applied in a VM, with the file manager open, cropped
to 16:10 at full height and scaled to 480x300. KDE and GNOME show the whole desktop (GNOME's crop
keeps the right edge, so the quick settings menu stays in); Xfce's crop keeps the left edge, with
the desktop icons and the panel's launchers. To redo one, take a new screenshot of the same scene
and crop it the same way.

## NVIDIA driver table

`src/utils/NvidiaGenerations.inc` maps NVIDIA PCI device IDs to the driver branch that supports
them (current, 580xx, 470xx, or none). It is generated from the supported-GPU list that ships
with the driver; don't edit it by hand. Regenerate it when a new NVIDIA driver moves cards to a
legacy branch (or a new legacy branch appears; the script and `DriverPlan::NvidiaBranch` then need
the new branch too), with the current `nvidia-utils` installed:

```bash
python3 -I scripts/gen-nvidia-generations.py \
    /usr/share/doc/nvidia/html/supportedchips.html "$(pacman -Q nvidia-utils)" \
    > src/utils/NvidiaGenerations.inc
```

Device IDs newer than every legacy entry are treated as current, so new cards work without a
regeneration. Driver package names must also be in `src/helper/DriverPackages.h`, which
archer-helper enforces.

## Technical Details

- **Language:** C++20
- **GUI Framework:** Qt6 Widgets (Core, Gui, Widgets, Concurrent)
- **Build System:** CMake 3.16+
- **Resources:** stylesheet, icons and theme previews are compiled in with `qt_add_resources`
- **Threading:** the GUI thread never blocks on external commands; theme reads and changes and
  hardware detection run with `QtConcurrent::run` and report back through a `QFutureWatcher`
- **Optimization:** Link Time Optimization (LTO) enabled for Release builds
- **Desktop Environments:** Full support for KDE Plasma, GNOME, and Xfce theme switching
