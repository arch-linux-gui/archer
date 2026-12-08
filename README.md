# Archer (ALG Welcome App)

**Archer** is a fast, lightweight welcome/onboarding application for ALG, built with Qt6 and
modern C++. It launches the Calamares installer on the live ISO, launches the ALG app store post
install, and provides a few onboarding utilities (mirrorlist refresh, screen resolution, system
updates, autostart, light/dark theme toggling).

## Prerequisites

- **C++ Compiler:** GCC 7+ or Clang 5+ with C++17 support
- **CMake:** 3.16+
- **Qt6:** Core, Widgets, Gui modules
- **spdlog** and **fmt:** logging
- **Catch2** (v3): test suite only, needed with the default `-DBUILD_TESTS=ON` (falls back to
  CMake `FetchContent` if not installed locally)

On Arch Linux:

```bash
sudo pacman -S qt6-base spdlog fmt catch2 cmake make gcc
```

## Building

```bash
git clone https://github.com/arch-linux-gui/archer.git
cd archer
./build.sh              # or: cmake -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j$(nproc)
./build/archer
```

Install system-wide:

```bash
sudo cmake --install build
```

This installs the binary to `bin/archer`, the desktop file to `share/applications/archer.desktop`,
the icon to `share/pixmaps/archer.png`, and the stylesheet to `share/archer/styles.qss`, relative
to the install prefix (`/usr/local` by default).

### Packaging (PKGBUILD)

A `PKGBUILD` is provided for a proper pacman-managed install instead of `cmake --install`:

```bash
makepkg -si
```

Its `depends` are audited from every external binary the app actually shells out to; desktop-
environment-specific tools (theme switching, display settings, terminal emulators) are
`optdepends` rather than `depends`, since a given ALG edition only needs its own DE's tools.

## Testing

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j$(nproc)
ctest --test-dir build --output-on-failure
```

Pass `-DBUILD_TESTS=OFF` to `cmake -B build` to skip building the test suite entirely.

## Command-Line Options

```bash
archer [options]

Options:
  --version             Display version information
  -h, --help            Show help information
  -n, --no-autostart    Ignored (kept for compatibility)
  -d, --debug           Enable debug-level logging (equivalent to -v)
  -v, --verbose         Increase log verbosity (-v for debug, -vv for trace)
  --log-level <level>   Set the log level explicitly (trace, debug, info,
                         warn, error, critical, off)
```

## Autostart

The package installs `/etc/xdg/autostart/archer.desktop`, so Archer opens at login on the live
ISO and for new users. The **AutoStart** switch in the header stores the user's choice in
`~/.config/autostart/archer.desktop` (`$XDG_CONFIG_HOME/autostart`): turning it off writes an
entry with `Hidden=true` that overrides the system one; turning it on removes that override. No
root password is needed, and launching Archer never changes the setting.

Logs are written to stderr and to a log file — `/var/log/archer/archer.log` if writable, falling
back to a temp location (e.g. `/tmp/archer.log`) otherwise. The chosen path is printed at debug
level on startup.

## License

MIT — see [LICENSE](LICENSE).

## Authors

DemonKiller, Akash6222, harshau007 — ALG Core Team. Website: https://www.arkalinuxgui.org
