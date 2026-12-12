# Changelog

All notable changes to this project are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/).

## [Unreleased]

### Removed

- The "Refresh & Update" button and `archer-helper`'s `refresh-update` verb (with
  `Updates::syncArgs()`): "Update System" now forces the refresh itself when it is needed (see
  Changed). The helper and the GUI ship in one package, so the old verb isn't kept as an alias;
  the helper rejects it like any unknown verb. The button's grid cell is left empty for now.
- The in-repo `PKGBUILD` and `release.yml`'s `package` job. ALG builds archer from
  `alg-pkgbuild/apps/archer/PKGBUILD` (via `build-packages.sh`, into `[alg-repo]`), and nothing
  used the package the job attached to GitHub Releases; keeping a second PKGBUILD in step only
  let the two drift. Releases still ship the binary tarball.

### Fixed

- The mirrorlist update could start while a system update ran (and the other way round only
  showed a toast). Archer now runs one privileged operation at a time: the system update, the
  mirrorlist page and the Hardware and Drivers page each check the others first, and closing the
  window waits for any of them.
- KDE: the Qogir Light/Dark presets now change the icon theme in the running session. Archer wrote
  `kdeglobals [Icons] Theme` with `kwriteconfig6` and then ran `plasma-changeicons`, which does
  nothing (not even tell running apps) when kdeglobals already names the theme. So the panel,
  menus and toolbars kept Breeze until the next login; only the Breeze presets worked, because
  their global theme sends its own icon notice. `plasma-changeicons` now writes the setting
  itself; `kwriteconfig6 --notify` is the fallback when it is missing or fails. Every
  `kwriteconfig6` call passes `--notify`, so running apps see the change as they do when
  System Settings makes it.

### Added

- "Hardware and Drivers" page (`HardwarePage`), in the home grid's free cell. It shows the
  processor, each graphics card with the kernel driver in use ("No driver loaded" highlighted),
  the memory and the hypervisor, read by `Hardware::detect()`/`readSystemState()` from `/proc`,
  `/sys`, `pci.ids`, the pacman database and `pacman.conf` on a worker thread (no programs are
  run). `DriverPlan::recommend()` turns that into rows to check: CPU microcode (and removing the
  other vendor's), the NVIDIA driver branch the card needs (`nvidia-open`, or the 580xx/470xx
  legacy driver from Chaotic-AUR, chosen from NVIDIA's supported-GPU list in
  `NvidiaGenerations.inc`) including a switch away from a branch that dropped the card,
  `nvidia-prime` on hybrid laptops, Mesa/Vulkan/VA-API, removing `xf86-video-intel`, and VM guest
  tools. Rows that need a disabled Chaotic-AUR say so and offer to open Explorer. Apply confirms
  the exact packages, units and commands, then runs `archer-helper install-drivers` and shows its
  log; "Copy for bug reports" copies a plain-text hardware summary.
- `archer-helper install-drivers [--install PKG]... [--remove PKG]... [--enable UNIT]...`, for
  the packages and units in `src/helper/DriverPackages.h` only: `pacman -Rns` of the installed
  removals, then `pacman -Syu --needed` (or `-Syyu`, decided as for `system-update`) of the
  installs, then `grub-mkconfig` when microcode was removed or newly installed and
  `/boot/grub/grub.cfg` exists (also after a failed install that followed a removal: `grub.cfg`
  would otherwise name a deleted `/boot/*-ucode.img` and the computer would not start), then
  `systemctl enable`. systemd-boot entries that still load a removed microcode image are
  reported. The polkit action's description mentions drivers.
- Theme page previews for the GNOME and Xfce presets (`assets/previews/{gnome,xfce}-*.png`):
  screenshots of each preset applied, so the cards show the real theme instead of a drawn swatch.
- `archer-helper` (`src/helper`, plain C++20, installed to `$LIBEXECDIR/archer-helper`,
  `/usr/lib/archer/` in the package) and its polkit action `org.arkalinuxgui.archer.run-helper`.
  pkexec now runs only the helper, which accepts the verbs `system-update` and
  `update-mirrorlist` with allow-listed options, refuses to run unless started by pkexec as root,
  reports a locked pacman database, and replaces the mirrorlist atomically (keeping
  `mirrorlist.bak`) only when reflector produced servers. Previously any argv was run as root via
  `pkexec pacman ...` / `pkexec reflector ...`.
- `ProcessRunner`: one asynchronous QProcess-based runner (no threads, no `waitFor*`) whose result
  distinguishes failed start, crash, dismissed or failed authentication, locked pacman database,
  rejected request and other failures, each with its own message in the log and toast.

- Full UI redesign, built against an HTML/JS mockup produced with Claude's Design tool
  (`design/Archer.dc.html`) after an earlier dialog-based attempt at this same feature didn't look
  right. `WelcomeWindow` is now a single resizable/maximizable window (minimum width 520, height
  sized to the current page's content, `setFixedSize` removed) hosting a `QStackedWidget` of pages, replacing every popup dialog:
  - `MirrorListDialog` → `MirrorlistPage` (`QDialog` → `QWidget`): its config view and progress-log
    view, previously a dialog plus a second log `QDialog` spawned from it, are now two widgets in
    a small internal `QStackedWidget` within the one page. Execution logic (the reflector
    `pkexec` call, the `jthread` worker, `MirrorListParsing`) is unchanged.
  - `AboutUsDialog` → `AboutPage` (`QDialog` → `QWidget`), no longer modal.
  - New `ThemePage`: the theme-selector UI this milestone actually needed, built on the
    `Themes::ThemeManager` preset backend (`availablePresets()`/`currentPresetId()`/
    `applyPreset()` — KDE Breeze/Qogir, GNOME Adwaita/Orchis Red, Xfce Adwaita/Qogir, each with
    Tela Circle icons and McMojave cursors (Vimix on GNOME) on the ALG side; the page's note under
    the ALG family comes from `ThemeManager::algThemeNote()`, so it names the right cursors per
    desktop). Presents every preset the active `ThemeManager` reports as a grid of preview cards
    grouped by family, with an explicit Cancel/Apply confirmation bar rather than instant-apply, matching the mockup.
  - New `src/dialogs/PageChrome.h`: the "‹ Back / title" bar shared by all three non-home pages,
    factored out once it was clearly the same widget four times over (Mirrorlist's two sub-views,
    Theme, About). Sets its own stylesheet directly rather than relying on the app-wide one, since
    a widget's local style sheet otherwise shadows the ancestor's for its subtree — the bug that
    made the bar render unstyled on `ThemePage`'s light background before this fix.
  - Home page gained a toast-notification system (a floating `QLabel` over the whole window,
    auto-hiding after 1.8s) and a collapsible inline activity log (`QPlainTextEdit`, "› View
    Logs"), both used across every page action instead of only Mirrorlist having any feedback
    mechanism. The log is 140px tall and sits directly under the buttons; expanding it grows the
    window by that much and collapsing shrinks it back, unless the user has resized or maximized
    the window. Pages that aren't shown get an `Ignored` size policy so the stack (and the window)
    follows the current page instead of the tallest one.
  - "Install & Setup" (renamed "Basic Utilities") gained a **Set System Theme** button (opens
    `ThemePage`). A new
    "Project Information" **Website** button was also added (`arkalinuxgui.org`, previously only reachable from inside
    the About dialog).
  - The "Dark Theme:" checkbox is gone (superseded by the Theme page); "More Options" as a
    section is gone entirely, its one remaining control (Autostart) moved into the header row.
- `Themes::ThemeManager` redesigned from a binary toggle to a four-preset catalog per desktop
  environment — every DE now offers its own stock look ("Default") and the ALG look ("ALG
  Theme"), each in light and dark:
  ```cpp
  struct ThemePreset { QString id; QString displayName; QString family; bool isDark; };
  virtual QVector<ThemePreset> availablePresets() const = 0;
  virtual QString currentPresetId() = 0;
  virtual void applyPreset(const QString& id) = 0;
  ```
  replacing `getCurrentTheme()`/`setTheme(bool)`. Preset catalog, grounded against the actual
  upstream install scripts (vinceliuice's Orchis-theme/Tela-circle-icon-theme/Qogir-theme repos)
  to get exact installed folder/theme names right, not guessed:
  - **KDE**: Default = Breeze Light/Dark (`lookandfeeltool --apply org.kde.breeze[dark].desktop`,
    unchanged — the stock look-and-feel package already resets icons/cursor to Breeze's own as
    part of applying the full package). ALG = Qogir Light/Dark (`plasma-apply-colorscheme` +
    window-deco `kwriteconfig6`, as before) **plus new**: icon theme set to
    `Tela-circle`/`Tela-circle-dark` (`kwriteconfig6` + best-effort live refresh via
    `plasma-changeicons`) and cursor set to `mcmojave-cursors` (`plasma-apply-cursortheme`).
  - **GNOME**: previously the app had no real "stock GNOME" path at all — the old binary toggle
    always applied Orchis Red, just switching its light/dark variant. Now Default = Adwaita
    Light/Dark is a real, selectable option (`gtk-theme`/`icon-theme`/`cursor-theme` reset to
    `Adwaita`/`Adwaita-dark` via `gsettings`, shell theme reset to empty = built-in default). ALG =
    Orchis Red Light/Dark (unchanged GTK/shell/icon settings) **plus new**: `cursor-theme` set to
    `mcmojave-cursors` (previously never touched at all).
  - **Xfce**: previously `setTheme()` auto-detected "is the current theme already Qogir?" and only
    ever touched `/Net/ThemeName` — icons and cursor were never set. Now Default = Adwaita
    Light/Dark and ALG = Qogir Light/Dark are both explicit, and both paths now also set
    `/Net/IconThemeName` (`Adwaita` / `Tela-circle`,`Tela-circle-dark`) and the previously-untouched
    `/Gtk/CursorThemeName` (`default` / `mcmojave-cursors`) via `xfconf-query`.
  - `Themes::isDarkTheme()`'s existing keyword-substring check needed no changes — every new theme
    name (`Adwaita-dark`, `Tela-circle-dark`, `Qogirdark`, `Orchis-Red-Dark`) already contains the
    bare `"dark"` keyword it already matches on.
  - `PKGBUILD` `optdepends` gained the actual runtime packages this introduces:
    `plasma6-themes-qogir-git` (KDE Qogir color scheme), `qogir-gtk-theme` (Xfce Qogir GTK theme),
    `orchis-theme` (GNOME, now in Arch's official `extra` repo), and the shared
    `tela-circle-icon` (icons, all three DEs; from [alg-repo]), `mcmojave-cursors` (KDE/Xfce
    cursor) and `vimix-cursors` (GNOME cursor) — none of these were previously listed even though
    `GNOMETheme` was already applying Orchis Red/Tela-circle before this change.
- `KDETheme::applyPreset()` expanded from 2 settings (color scheme, window decoration) to all 7
  categories System Settings' Appearance page exposes, per an explicit per-preset spec (Global
  Theme, Colors, Application Style, Plasma Style, Window Decorations, Icons, Pointers), grounded
  against this machine's real live KDE Plasma 6 session rather than guessed - both the exact
  config keys/values (`plasmarc [Theme] name=breeze-light`/`breeze-dark`, `kdeglobals [KDE]
  widgetStyle=Breeze`) and the actual behavior of `lookandfeeltool`/`plasma-apply-colorscheme`/
  `plasma-apply-cursortheme`, applied and verified end-to-end (config-file diffs, not just exit
  codes) for all 4 presets, then restored to a clean state afterwards. Found and fixed two real
  bugs along the way:
  - `kwinrc`'s decoration **engine** (`[org.kde.kdecoration2] library`) was never set, only the
    Aurorae theme id (`theme`) - so switching to Qogir's window decoration would silently no-op
    if `library` was still on `org.kde.breeze` (KDE's built-in decoration) from before. Now set
    explicitly every time (`org.kde.breeze` for stock, `org.kde.kwin.aurorae.v2` for Qogir).
  - The cursor theme argument was `McMojave-cursors`, but `plasma-apply-cursortheme`'s own error
    output confirmed the real installed theme name is lowercase `mcmojave-cursors` - fixed
    everywhere (KDE, GNOME, Xfce; GNOME/Xfce's `mcmojave-cursors` `gsettings`/`xfconf-query`
    values were already lowercase and correct, only KDE had the wrong case).
  - KDE's stock Breeze presets now set a deliberately different cursor per light/dark than the
    color scheme name would suggest (`default-light` → cursor `breeze_cursors`, `default-dark` →
    cursor `Breeze_Light`) - confirmed via the live session that this isn't a mistake: the cursor
    theme folder literally named `breeze_cursors` reports `Name=Breeze Dark` in its own
    `index.theme`, and `lookandfeeltool --apply org.kde.breeze.desktop` (light) applies that exact
    cursor as part of its own bundle.
  - Per explicit confirmation: `Plasma Style` is `Qogir-dark` for *both* ALG Light and ALG Dark
    (the Qogir plasma-theme package ships one dark-panel desktop theme used for both color
    variants, not a separate light one) - not a copy-paste error.
- Fixed the actual cause of ALG icon themes not visibly applying on KDE: the icon-theme
  live-refresh call (`plasma-changeicons <name>`) was run by bare name via `QProcess::execute`,
  which resolves through `$PATH` - but on Arch this binary is installed to `/usr/lib/`, not
  `/usr/bin/`, so it was never actually on `PATH` and the call silently failed to even launch.
  Confirmed on a live session: `kdeglobals`'s `[Icons] Theme` was already being written correctly
  the whole time, it just never got a live-refresh signal, so it stayed showing Breeze until
  something else (e.g. opening System Settings) happened to trigger one. `KDETheme` now tries the
  known `/usr/lib/plasma-changeicons` path first, falling back to bare-name `PATH` resolution for
  other distros' packaging. (While upgrading `tela-circle-icon-theme` to track this down, also
  confirmed the icon folder names this app already used - `Tela-circle`/`Tela-circle-dark` - are
  still correct in the repackaged `extra/tela-circle-icon-theme-standard`; the bug was never a
  naming mismatch.)
- `src/utils/Themes.cpp` split into `src/utils/Themes.{h,cpp}` (just the shared `ThemeManager`
  interface, `ThemePreset`, `isDarkTheme()`, and the `getThemeManager()` factory) plus
  `src/utils/themes/{kde,gnome,xfce}.{h,cpp}` for each DE's actual implementation - the single
  file had grown to over 500 lines covering three unrelated theming backends as the KDE preset
  config grew from 2 categories to 7. Pure reorganization, no behavior change beyond the
  `plasma-changeicons` fix above; verified via a clean rebuild and a full `ctest` pass.
- `Updates::updateSystem()`/`syncDatabases()` (per-DE terminal dispatch: `konsole`/`kgx`/
  `xfce4-terminal` running `sudo`/`pkexec pacman`) replaced by a single DE-agnostic
  `Updates::Runner`, matching how `MirrorlistPage` already runs `reflector`: a `pkexec pacman
  <args>` `QProcess` on a `jthread`, merged-channel output streamed line-by-line into Home's
  activity log via `lineOutput(QString)`/`finished(int)` signals, instead of opening a detached,
  uncaptured terminal window. `pkexec` already talks to whichever polkit agent the desktop
  environment provides, so unlike the old per-DE terminal dispatch there's nothing DE-specific
  left to select — `Updates::updateArgs()`/`syncArgs()` are now plain pure functions returning
  the pacman argument list, no `desktopEnv` parameter needed. `WelcomeWindow` opens the activity
  log automatically when either operation starts, disables both Update System and Sync
  Repositories buttons for the duration (pacman's own database lock would serialize/conflict on
  concurrent runs anyway), and re-enables them with a success/failure line in the log and a toast
  once `Runner::finished(exitCode)` fires.
- Archer's own UI now follows the system's light/dark state instead of assuming dark. Root cause:
  several colors were hardcoded (e.g. the GNOME/ALG Defaults title-bar text was hardcoded white,
  worked around by hand rather than fixed), and `ThemePage`'s intended light content background
  never actually painted when embedded in the `QStackedWidget` (a plain `QWidget`'s stylesheet
  `background-color` doesn't reliably paint unless it's top-level or has `WA_StyledBackground`
  set) — the two combined into genuinely unreadable white-on-white text on GNOME Light and ALG
  Light. Fixed by centralizing every color that needs to vary in a new
  `src/dialogs/AppPalette.h` (`AppPalette::Palette`, `darkPalette()`/`lightPalette()`/
  `forSystem(bool)`), a new `Themes::isSystemDark(desktopEnv)` (reuses the existing
  `ThemeManager::currentPresetId()` detection, defaulting dark if undetectable), and a new
  `@TOKEN@`-templated `styles.qss` (WelcomeWindow substitutes ~17 tokens from `AppPalette` at load
  time; the ~90% of the file that's already theme-neutral is untouched). `MirrorlistPage`,
  `ThemePage`, and `AboutPage` each take a `bool dark` constructor argument and expose a public
  `applyTheme(bool dark)`; `PageChrome::buildSubHeader()` gained a matching `styleSubHeader()` so
  the shared "‹ Back" bar can be restyled the same way after construction. Re-themes live, with no
  restart, immediately after a successful `ThemePage` Apply (new `ThemePage::themeApplied()`
  signal → `WelcomeWindow::applySystemTheme()`, which re-resolves `Themes::isSystemDark()` and
  cascades the new palette to the app-wide stylesheet, both Home page separators, and all three
  pages). Verified with a scratch test harness (a patched, non-shipping copy of `WelcomeWindow`
  exposing a test-only page-navigation hook) against both a real live dark KDE session and a
  simulated light `QPalette`, screenshotting Home/Mirrorlist/Theme/About in both. The Mirrorlist
  "Sort By" `QComboBox`'s hardcoded dark background (pre-existing, out of scope for this change)
  is now visibly low-contrast in a light system theme — noted as a follow-up, not fixed here.

- `VERSION` file as the single source of truth for the project version.
- Pre-commit hook (`scripts/bump-version.sh`, installed via `scripts/install-hooks.sh`) that
  auto-bumps the patch component of `VERSION` on every commit. Minor/major bumps stay a
  deliberate manual edit.
- This `CHANGELOG.md`.
- `spdlog`/`fmt`-based logging: a small `src/utils/Logging.{h,cpp}` component configures the
  process-wide default logger (colored stderr sink + file sink, preferring
  `/var/log/archer/archer.log` and falling back to a writable temp location) once at the very top
  of `main()`, before `QApplication` is constructed.
- CLI verbosity flags: `-d`/`--debug` (debug level), repeatable `-v`/`-vv`/`--verbose` (debug/trace,
  ssh-style), and an explicit `--log-level <name>` for scripting. Resolved from raw `argv` before
  `QApplication` exists so logging is live from the first line of `main()`.
- `--version` is now a manually-registered long-only option (`QCommandLineParser::addVersionOption()`
  was dropped) so `-v` is free to mean "verbose" instead of "version".
- Catch2-via-CTest test suite (`tests/CMakeLists.txt`, `find_package(Catch2 3 QUIET)` with a
  `FetchContent` fallback), replacing the old hand-rolled `calamares_status_test` binary. One
  `archer_tests` binary, `catch_discover_tests`-registered so `ctest` reports per-`TEST_CASE`
  pass/fail. Covers: the Calamares test hook (as before) plus a real assertion against the new
  `/proc`-based `isProcessRunning()` probe (spawns and kills a real child process — no dependency
  on Calamares being installed); the actual-Calamares-detection case uses Catch2's `SKIP()` with an
  explanation when `/usr/bin/calamares` isn't present, which is always true in CI; `KDETheme`'s
  color-scheme parsing; `getThemeManager`'s DE dispatch; `Resolution`/`Updates`'s new `commandFor()`
  DE dispatch (see below); and `MirrorListParsing::parseLine`'s regex parsing (see below).
  `ctest --output-on-failure` wired into both `build.yml` and `release.yml`, and `catch2` added to
  both workflows' `pacman -S` lists and the README prerequisites/install line.
- `PKGBUILD` for a proper pacman-managed install (`makepkg -si`). `depends` is derived from
  auditing every external binary the app actually shells out to (`grep`-ing every
  `QProcess::start`/`startDetached`/`execute` call site and the strings passed to `bash -c`/
  `sh -c`): `qt6-base`, `spdlog`, `fmt` (this app's own libraries), `polkit` (`pkexec`),
  `xdg-utils` (`xdg-open`), `reflector`, and `sudo`. Desktop-environment-specific tools
  (`kcmshell6`/`qdbus6`/`lookandfeeltool`/`plasma-apply-colorscheme`/`kwriteconfig6`/`konsole` for
  KDE; `gnome-control-center`/`kgx`/`gsettings` for GNOME; `xfce4-display-settings`/
  `xfconf-query`/`xfce4-terminal` for Xfce) are `optdepends`, not `depends` — a given ALG edition
  only needs its own DE's tools, and every edition already ships them as part of the desktop
  install itself, so hard-depending on all three would bloat every install regardless of DE.
  `pkgver()` derives from the repo's own `VERSION` file rather than a git-describe heuristic, since
  `VERSION` is already this project's single source of truth (M1). `build.yml` gained a separate
  `format` job (`clang-format --dry-run --Werror`, parallel to `build` so a formatting nit doesn't
  wait behind a full build to be reported) now that the whole tree has been brought into
  `.clang-format` compliance (see below). `release.yml` gained a `package` job (`needs: [build,
  release]`, since the git tag the PKGBUILD's source pins to only exists once the `release` job
  creates it) that builds the `.pkg.tar.zst` with `makepkg --syncdeps` as an unprivileged user in
  the job's own fresh `archlinux` container (which starts from base, so it is already clean; a
  devtools chroot can't run there, since systemd-nspawn fails inside the container) and attaches it to the GitHub Release alongside the existing raw
  `tar.gz`. Marked `continue-on-error: true` and gated on the release job having already
  succeeded, so a package-build failure is reported but never blocks the plain-binary release.

- `sanitize` job in `build.yml`: a Debug build with `-fsanitize=address,undefined
  -fno-omit-frame-pointer` (and the matching linker flag), running the full `ctest` suite under
  ASan/UBSan on every PR. Parallel to `format`/`build`, not gating them, so a sanitizer regression
  is reported without slowing down the plain build.

### Changed

- "Update System" decides on the root side whether to force a database refresh: `archer-helper`
  runs `pacman -Syyu` instead of `-Syu` when `/etc/pacman.conf` or a `/etc/pacman.d/*mirrorlist`
  file (`mirrorlist`, `chaotic-mirrorlist`) changed after the oldest database in
  `/var/lib/pacman/sync`, or when there are no databases yet, and logs which one it chose and
  why. After switching mirrors, a plain `-Sy` keeps the local databases until the new mirror
  has newer ones. "Changed" is the later of mtime and ctime, because pacman sets a database's
  mtime to the server's Last-Modified time and package-installed mirrorlists carry the
  package's. If a file can't be read, the helper logs it and uses `-Syu`. The GUI can't ask for
  a forced refresh.
- System update and mirrorlist update run on `ProcessRunner` instead of `std::jthread` read
  loops: a last output line without a newline is no longer lost, "completed successfully" no
  longer appears when pkexec didn't run, and a second click on Update while reflector runs is
  ignored instead of freezing the window. `MirrorListSignals` is gone.
- Closing the window during an update asks first and, if confirmed, hides it and quits when the
  update has finished, instead of cutting pacman's output pipe.
- The installer is started with `QProcess::startDetached("/etc/calamares/launch.sh")` (no
  `bash -c`, no detached thread); xfce4-display-settings runs without `bash -c`, and KDE's display
  settings now really get the cleaned environment; `Extras::openUrl` opens only http/https URLs.
- The fallback log moved from `/tmp/archer.log` to `~/.local/state/archer/archer.log`.
- The `isProcessRunning` test no longer depends on whether some `sleep` runs on the host.

- `release.yml`'s `package` job now sets the PKGBUILD's `pkgver` to the version being released
  (and checks that the release job's `v$VERSION` tag exists) before `extra-x86_64-build`. It
  used the committed `pkgver` (4.3.0), whose `#tag=v$pkgver` source doesn't exist, so the job
  always failed, silently because of `continue-on-error`.
- Autostart now follows the XDG Autostart spec and respects the user's choice. CMake installs
  `archer.desktop` to `${CMAKE_INSTALL_FULL_SYSCONFDIR}/xdg/autostart` (`/etc/xdg/autostart`
  with prefix `/usr`), so Archer starts on the live ISO and for new users again, as
  `alg-welcome` 3.x did. Turning the AutoStart switch off writes a per-user
  `$XDG_CONFIG_HOME/autostart/archer.desktop` with `Hidden=true`; turning it on removes that
  override (or writes a normal entry when no system entry exists, e.g. a `/usr/local` build).
  `main()` no longer force-enables autostart on every launch, which undid the user's choice;
  `-n`/`--no-autostart` is still accepted but now does nothing. Disabling no longer runs
  `pkexec rm` (a root prompt for a file the user owns, which blocked the GUI and ignored the
  result): the per-user file is written with `QSaveFile`/`QFile`, the functions return
  `[[nodiscard]] bool`, and the switch shows a toast and flips back if the change failed.
  `Autostart::checkFileExists()` is now `Autostart::isAutostartEnabled()`, which also honours
  `X-GNOME-Autostart-enabled=false`. Paths are injectable (`Autostart::Locations`) and covered by
  new Catch2 tests (`tests/unit/test_autostart.cpp`).
- `CMakeLists.txt` now reads `PROJECT_VERSION` from `VERSION` via `file(STRINGS ...)` instead of
  a version hardcoded in the `project()` call.
- `release.yml` now extracts the release version from `VERSION` instead of grepping
  `CMakeLists.txt`, and the release-trigger check and path filter both watch `VERSION` instead of
  `CMakeLists.txt`.
- Renamed the project/binary/package identity from `alg-welcome` to `archer` (part of the
  ALG-wide push toward recognizable, HPC-cluster-inspired codenames, mirroring
  `alg-installer` → *Challenger*). Affects: CMake project/target name, the
  `ARCHER_VERSION` compile definition (was `ALG_WELCOME_VERSION`), the desktop file
  (`alg-welcome.desktop` → `archer.desktop`), the app icon (`welcome.png` → `archer.png`), install
  destinations (`share/alg-welcome` → `share/archer`), the autostart source/target desktop-file
  paths, `app.setDesktopFileName()`, and all CI/release artifact names and install instructions.
  This is a full rebrand, not just an internal codename: the window title, the About Us dialog's
  app-name label, and the desktop entry `Name=` are all now `Archer` (desktop `Comment=ALG Welcome
  and onboarding utility`). The in-window header text ("Welcome to ALG!") is unchanged.
- Replaced the ad-hoc `src/utils/Logger.h` wrapper (a thin `qDebug()`/`qWarning()`/`qCritical()`
  wrapper) and ~70 raw `qDebug()`/`Logger::` call sites across `main.cpp`, `WelcomeWindow.cpp`,
  `Autostart.cpp`, `Themes.cpp`, `Resolution.cpp`, `Updates.cpp`, `Extras.cpp`, and
  `MirrorListDialog.cpp` with direct `spdlog::` calls at appropriate levels. `MirrorListDialog.cpp`
  in particular had its firehose of tracing releveled: routine UI plumbing and per-line parsing
  detail moved to `trace`, operation parameters to `debug`, the update start/finish bookends to
  `info`, and `reflector`'s own `WARNING`/`ERROR` output now surfaces at the matching `spdlog`
  level. A few redundant lines (derivable from adjacent ones) were deleted outright rather than
  releveled.
- `find_package(spdlog REQUIRED)` / `find_package(fmt REQUIRED)` added to `CMakeLists.txt`, linked
  into both the `archer` and `calamares_status_test` targets; `spdlog fmt` added to both CI
  workflows' `pacman -S` dependency lists and to the README prerequisites/install line.
- `Extras::isCalamaresRunning()` no longer only trusts this app's own in-process
  `std::atomic<bool>` bookkeeping (set only around this app's own launch of Calamares, so it
  never noticed a Calamares instance started any other way, or one still running across an app
  restart). It now also probes `/proc` for a real running `calamares` process via a new
  `Extras::isProcessRunning(name)` helper, and returns true if either signal says so. The
  `ENABLE_TEST_HOOKS`/`setCalamaresRunningForTest()` seam is unchanged.
- `Resolution::screenResolution()` and `Updates::updateSystem()` each split into a pure
  `commandFor(desktopEnv)` (which DE maps to which program/arguments — now unit-testable without
  launching anything) and the existing execution logic, which is otherwise unchanged (including
  the KDE branches' environment-variable stripping).
- `MirrorListDialog::processLogLine()`'s reflector-output regex parsing extracted into a new pure
  `MirrorListParsing::parseLine()` (`src/dialogs/MirrorListParsing.{h,cpp}`, no `QWidget`
  dependency), now unit-tested directly with sample `reflector --verbose` lines. `processLogLine()`
  itself is now a thin wrapper that also logs `reflector`'s own `WARNING`/`ERROR` lines at the
  matching `spdlog` level.
- `KDETheme::getColorSchemeFromFile()` and `KDETheme::formatColorScheme()` made `public static`
  (neither touched instance state) so they're unit-testable without a live KDE session.
- Root `CMakeLists.txt` split by directory: it now only declares the project/version, runs
  `find_package()`, creates the `archer` target from `src/main.cpp`, links libraries, and
  `add_subdirectory(src)`/`add_subdirectory(tests)`s. `src/CMakeLists.txt`,
  `src/dialogs/CMakeLists.txt`, and `src/utils/CMakeLists.txt` each own a
  `target_sources(archer PRIVATE ...)` block for their own files. Pure build-system
  reorganization — no source, target, or install-rule behavior changed; verified via a clean
  rebuild, a full `ctest` pass, and an equivalent `compile_commands.json`.
- Reformatted every `.cpp`/`.h` under `src/` and `tests/` with `clang-format` per the existing
  (previously unenforced) `.clang-format` config, so the new `format` CI job (see above) starts
  from a clean baseline instead of being red from its first run. Whitespace/brace-style only — no
  behavior change; verified via a clean rebuild and a full `ctest` pass before and after.
- `CMAKE_CXX_STANDARD` bumped from 17 to 20, unlocking `std::jthread` for the RAII fix below. Built
  clean with zero new warnings; nothing else in the codebase or its Qt6 dependency needed to
  change.
- `MirrorListDialog`'s two rule-of-zero violations (the only hand-written destructor in the
  codebase) removed: `MirrorListSignals* workerSignals` (heap-allocated, manually `delete`d) is now
  a plain value member — no allocation at all, since its lifetime is exactly the dialog's — and
  `std::unique_ptr<std::thread> updateThread` (manually `join()`ed) is now a `std::jthread`, which
  auto-joins on destruction. `~MirrorListDialog()` is gone entirely; the implicit destructor is
  correct. Verified via a full rebuild and `ctest` pass under `-fsanitize=address,undefined` (see
  the new `sanitize` CI job above).
- `WelcomeWindow`'s three near-identical "try the installed path, fall back to the current
  directory" loops (window icon, header logo, stylesheet) consolidated into one
  `WelcomeWindow::resolveExistingPath()` helper.
- `-n`/`--no-autostart` (registered on the CLI parser since M1 but never actually checked) is now
  wired up: `main()` skips the boot-time `Autostart::toggleAutostart(true)` call when the flag is
  set, matching the option's own `--help` description.
- Remaining "Arch Linux GUI" branding text replaced with "Arka Linux GUI" in `main.cpp`
  (`QApplication::setOrganizationName()`, `setApplicationDescription()`) and `PKGBUILD`'s
  `pkgdesc`. Left unchanged: mentions of the Arch Linux *distribution* itself (README's "On Arch
  Linux:", the `archlinux:latest` CI container images, the reflector mirror path in the test
  fixture) and the `arch-linux-gui` GitHub org slug in repo URLs, which is confirmed live via
  `git remote -v` and not a branding string to rewrite.
- Stale `alg-welcome` repo-name references in the GitHub URLs updated to `archer` (the repo itself
  was renamed upstream as part of M2, but `PKGBUILD`'s `url=`/`source=` and `README.md`'s
  `git clone`/`cd` instructions still pointed at the old name). `WelcomeWindow.cpp`'s GitHub button
  links to the org page (no repo name in the URL), so it needed no change.

### Removed

- Dead code: `WelcomeWindow::onTutorials()` (defined, never connected to any widget), the
  commented-out `app.setApplicationName("Welcome to ALG")` line in `main.cpp`, and the
  explicitly-marked "backward-compat overload (unused)" `MirrorListDialog::startMirrorListUpdate(const
  QString&)`.
