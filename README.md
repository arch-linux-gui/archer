# Archer (ALG Welcome App)

**Archer** is a fast, lightweight welcome/onboarding application for ALG, built with Qt6 and
modern C++. It launches the Calamares installer on the live ISO, launches the ALG app store post
install, and provides a few onboarding utilities (mirrorlist refresh, screen resolution, system
updates, autostart, light/dark theme toggling, and a Hardware and Drivers page).

### Hardware and Drivers

The page reads the hardware from `/proc`, `/sys` and `pci.ids` (no `lspci` or other programs, on
a worker thread) and shows the processor, the graphics cards, the memory and, in a virtual
machine, the hypervisor. It informs; it doesn't push, and it never removes anything:

- **Processor microcode:** whether the microcode for the processor's vendor (`intel-ucode` or
  `amd-ucode`) is installed. In a virtual machine it notes that VMs don't load microcode.
- **Graphics:** for each card, the driver in use, described plainly ("nouveau (open-source
  driver)", "nvidia (NVIDIA's driver)"), the driver packages installed, and what that means:
  for example an NVIDIA driver that is installed but not in use (ALG's boot menu has an NVIDIA
  entry, or the computer hasn't restarted since the install), an installed NVIDIA driver that
  doesn't support the card, or a card no NVIDIA driver supports any more (nouveau is the driver
  to use). Mesa is shown as installed, not offered: every desktop depends on it.
- **Options**, all unchecked, each with one sentence of what it gives: the microcode if it is
  missing; the NVIDIA driver for the card's generation (`nvidia-open`, prebuilt for
  `linux`/`linux-lts`, DKMS with headers otherwise, for Turing and newer; the 580xx or 470xx
  legacy driver from Chaotic-AUR for Maxwell to Volta and Kepler); Vulkan for AMD and Intel (with
  the 32-bit driver when multilib is on); Intel hardware video decoding; `nvidia-prime` on hybrid
  laptops; guest tools for QEMU/KVM, VirtualBox, VMware and Hyper-V. Options already installed
  say "Installed".

**Install with Explorer** starts `explorer --install <packages>`: Explorer, ALG's app store,
shows its own confirmation and installs them, resolving conflicts such as a switch between NVIDIA
driver generations. Options that need Chaotic-AUR while it is disabled can't be selected and
offer **Enable Chaotic-AUR in Explorer** (`explorer --settings`). Without Explorer installed the
page says so and can't install anything. Press **Rescan** after installing; "Copy for bug
reports" copies a plain-text summary of the hardware.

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
the icon to `share/pixmaps/archer.png` and the autostart entry to `/etc/xdg/autostart`, relative
to the install prefix (`/usr/local` by default). The stylesheet, icons and theme previews are
compiled into the binary as Qt resources.

### Packaging

archer is packaged for ALG from the `PKGBUILD` in
[alg-pkgbuild](https://github.com/arch-linux-gui/alg-pkgbuild) (`apps/archer`), which builds
from the `v$VERSION` tag that CI creates when `VERSION` changes on `main`, and is published in
`[alg-repo]`. Install it with `pacman -S archer` on ALG. Packagers elsewhere should pass
`-DCMAKE_INSTALL_PREFIX=/usr -DCMAKE_INSTALL_LIBEXECDIR=lib/archer` (see below).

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
back to `~/.local/state/archer/archer.log` (`$XDG_STATE_HOME/archer`, created mode 0700)
otherwise. The chosen path is printed at debug level on startup.

## Root access

Archer itself never runs as root, and it never installs or removes packages (the Hardware and
Drivers page hands that to Explorer). The "Update System" and mirrorlist buttons run
`pkexec /usr/lib/archer/archer-helper <verb>`, and the helper is the only program Archer asks
polkit for. It accepts two verbs and nothing else, and runs one at a time (Archer won't start a
second while one runs):

| Verb | Runs |
|---|---|
| `system-update` | `/usr/bin/pacman --noconfirm -Syu`, or `-Syyu` (see below) |
| `update-mirrorlist --country C... [--protocol P...] [--sort S] [--latest N] [--download-timeout N]` | `/usr/bin/reflector`, into a temporary file that replaces `/etc/pacman.d/mirrorlist` only if it lists at least one server (the old one is kept as `mirrorlist.bak`) |

`system-update` forces a full database refresh (`-Syyu`) when `/etc/pacman.conf` or any
`/etc/pacman.d/*mirrorlist` file (`mirrorlist`, `chaotic-mirrorlist`) changed after the oldest
`*.db` in `/var/lib/pacman/sync` was written, or when there are no databases yet: after a mirror
switch, a plain `-Sy` keeps the local databases until the new mirror has newer ones. A file's
change time is the later of its mtime and ctime (pacman sets a database's mtime to the server's
Last-Modified time). The helper decides this itself and prints its choice and the reason; Archer
can't request it. If a file can't be read, it falls back to `-Syu`.

Every value is checked against an allow-list, programs are run by absolute path with a minimal
environment, and `system-update` refuses to start while `/var/lib/pacman/db.lck` exists. The
polkit action is `org.arkalinuxgui.archer.run-helper` (`auth_admin_keep` in the active session,
`auth_admin` otherwise), installed to
`/usr/share/polkit-1/actions/org.arkalinuxgui.archer.policy`; its `exec.path` is generated from
`CMAKE_INSTALL_LIBEXECDIR` (ALG's PKGBUILD passes `lib/archer`).

## License

MIT — see [LICENSE](LICENSE).

## Authors

DemonKiller, Akash6222, harshau007 — ALG Core Team. Website: https://www.arkalinuxgui.org
