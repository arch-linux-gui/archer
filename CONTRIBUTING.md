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
│   │   ├── MirrorlistPage.cpp/h
│   │   ├── MirrorListParsing.cpp/h   # Pure mirrorlist parsing (unit tested)
│   │   ├── ThemePage.cpp/h       # Theme preset cards; reads/applies themes on a worker
│   │   ├── AppPalette.h          # Light/dark color tokens
│   │   └── PageChrome.h          # "< Back  Title" sub-header
│   └── utils/                    # Non-GUI logic, free functions and the theme managers
│       ├── Autostart.cpp/h       # Per-user XDG autostart override
│       ├── Extras.cpp/h          # Desktop/live-ISO detection, Calamares, URLs
│       ├── Logging.cpp/h         # spdlog setup
│       ├── Resolution.cpp/h      # Display settings launcher
│       ├── Themes.cpp/h          # ThemeManager interface, presets, runCommand()
│       ├── themes/               # Per-desktop theme managers: kde, gnome, xfce
│       └── Updates.cpp/h         # System updates
├── tests/
│   ├── unit/                     # Catch2 tests (archer_tests)
│   └── fixtures/                 # Config files the tests read (e.g. kde/*/kdeglobals)
├── assets/                       # Icons, compiled in as Qt resources
│   └── previews/                 # Theme page screenshots (see below)
├── scripts/                      # VERSION bump pre-commit hook and its installer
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

The KDE previews are screenshots of the presets themselves. The GNOME and Xfce ones are stand-ins,
cropped to 16:10 from older shots in the
[artwork](https://github.com/arch-linux-gui/artwork) repo's `desktop-screenshots/`, until someone
takes real ones. None of those shots shows a light ALG theme, so some presets share an image:

| Preview | Source (`desktop-screenshots/…`) |
|---|---|
| `gnome-default-light`, `gnome-default-dark` | `desktop-ss/pure/gnome.png` |
| `gnome-alg-light` | `desktop-ss/themed/gnome-41.png` (overview, dark shell) |
| `gnome-alg-dark` | `ss-with-apps/theme/gnome-41/files.png` |
| `xfce-default-light` | `ss-with-apps/pure/xfce-pure-apps.png` |
| `xfce-default-dark` | `desktop-ss/pure/xfce-pure.png` (bare desktop, no windows) |
| `xfce-alg-light`, `xfce-alg-dark` | `ss-with-apps/theme/xfce/xfce4-apps.png` (Qogir Dark) |

## Technical Details

- **Language:** C++20
- **GUI Framework:** Qt6 Widgets (Core, Gui, Widgets, Concurrent)
- **Build System:** CMake 3.16+
- **Resources:** stylesheet, icons and theme previews are compiled in with `qt_add_resources`
- **Threading:** the GUI thread never blocks on external commands; theme reads and changes run
  with `QtConcurrent::run` and report back through a `QFutureWatcher`
- **Optimization:** Link Time Optimization (LTO) enabled for Release builds
- **Desktop Environments:** Full support for KDE Plasma, GNOME, and Xfce theme switching
