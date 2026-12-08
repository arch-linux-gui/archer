# Maintainer: Arka Linux GUI <https://www.arkalinuxgui.org>
pkgname=archer
pkgver=4.3.0
pkgrel=1
pkgdesc="ALG Welcome App - onboarding and maintenance utility for Arka Linux GUI"
arch=('x86_64')
url="https://github.com/arch-linux-gui/archer"
license=('MIT')

# `depends` covers only what's needed regardless of desktop environment: polkit (pkexec runs
# /usr/lib/archer/archer-helper, the only thing Archer runs as root, for the system update and
# mirrorlist buttons; the package installs its polkit action), xdg-open (social links),
# reflector (mirrorlist update), and this app's own Qt6/logging libraries. Desktop-environment-
# specific tools (theme switching, display settings) are `optdepends` instead of `depends`,
# since a KDE install has no use for the Xfce/GNOME tooling and vice versa, and every
# supported ALG edition already ships its own DE's tools as part of the desktop install.
depends=(
    'qt6-base'
    'spdlog'
    'fmt'
    'polkit'    # pkexec + org.arkalinuxgui.archer.policy
    'xdg-utils' # xdg-open
    'reflector'
)
makedepends=('cmake' 'git')
checkdepends=('catch2')
optdepends=(
    'explorer: the ALG app store (Launch App Store button)'
    'plasma-workspace: KDE Plasma theme switching (plasma-apply-lookandfeel, plasma-apply-colorscheme, plasma-apply-desktoptheme, plasma-apply-cursortheme)'
    'kconfig: KDE Plasma theme switching (kwriteconfig6)'
    'qt6-tools: KDE Plasma window decoration reload (qdbus6)'
    'kcmutils: KDE Plasma display settings (kcmshell6)'
    'alg-plasma-settings: ALG theme KDE Plasma colors, window decorations and Plasma style (Qogir)'
    'gnome-control-center: GNOME display settings'
    'glib2: GNOME theme switching (gsettings)'
    'orchis-theme: ALG theme GNOME GTK/shell theme (Orchis Red)'
    'xfconf: Xfce theme switching (xfconf-query)'
    'xfce4-settings: Xfce display settings (xfce4-display-settings)'
    'alg-qogir-theme: ALG theme Xfce GTK/window-manager theme (Qogir)'
    'tela-circle-icon: ALG theme icons (theme selector, all desktop environments)'
    'mcmojave-cursors: ALG theme cursor (theme selector, KDE Plasma and Xfce)'
    'vimix-cursors: ALG theme cursor (theme selector, GNOME)'
)

# archer was packaged as alg-welcome up to 3.x.
provides=('alg-welcome')
conflicts=('alg-welcome')
replaces=('alg-welcome')

source=("archer::git+https://github.com/arch-linux-gui/archer.git#tag=v$pkgver")
sha256sums=('SKIP')

# The `VERSION` file (see project_management.md) is this project's single source of truth
# for its version, so derive pkgver from it directly instead of a git-describe heuristic.
pkgver() {
    cd "$srcdir/archer"
    tr -d '[:space:]' <VERSION
}

build() {
    cmake -B build -S "$srcdir/archer" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX=/usr \
        -DCMAKE_INSTALL_LIBEXECDIR=lib/archer \
        -DBUILD_TESTS=ON
    cmake --build build
}

check() {
    ctest --test-dir build --output-on-failure
}

package() {
    DESTDIR="$pkgdir" cmake --install build
    install -Dm644 "$srcdir/archer/LICENSE" "$pkgdir/usr/share/licenses/$pkgname/LICENSE"
}
