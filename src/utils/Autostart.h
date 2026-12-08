#ifndef AUTOSTART_H
#define AUTOSTART_H

#include <QString>
#include <QStringList>

// Autostart follows the XDG Autostart spec. The package installs a system entry,
// /etc/xdg/autostart/archer.desktop, so Archer starts on the live ISO and for every new user.
// The user's choice is a per-user entry with the same file name in $XDG_CONFIG_HOME/autostart,
// which takes precedence over the system one: turning autostart off writes an entry with
// Hidden=true, turning it on removes that override again (or, when there is no system entry,
// e.g. a /usr/local build, writes a normal entry). No root access is ever needed.
namespace Autostart
{
inline constexpr const char* DESKTOP_FILE_NAME = "archer.desktop";

struct Locations
{
    // System config dirs, in order of precedence ($XDG_CONFIG_DIRS, usually just /etc/xdg).
    QStringList systemConfigDirs;
    // The user's config dir ($XDG_CONFIG_HOME, usually ~/.config).
    QString userConfigDir;
};

// The real locations, from QStandardPaths::GenericConfigLocation.
Locations defaultLocations();

// True unless the effective entry (the user's override if there is one, otherwise the first
// system entry) has Hidden=true or X-GNOME-Autostart-enabled=false, or there is no entry at all.
[[nodiscard]] bool isAutostartEnabled( const Locations& locations );
[[nodiscard]] bool isAutostartEnabled();

// Enables or disables autostart for the current user. Returns false if the per-user entry could
// not be written or removed.
[[nodiscard]] bool toggleAutostart( bool enable, const Locations& locations );
[[nodiscard]] bool toggleAutostart( bool enable );
}  // namespace Autostart

#endif  // AUTOSTART_H
