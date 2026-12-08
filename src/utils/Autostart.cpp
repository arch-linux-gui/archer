#include "Autostart.h"

#include <spdlog/spdlog.h>

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QStandardPaths>

namespace Autostart
{

namespace
{

QString
userAutostartFile( const Locations& locations )
{
    return locations.userConfigDir + "/autostart/" + DESKTOP_FILE_NAME;
}

QString
systemAutostartFile( const Locations& locations )
{
    for ( const QString& dir : locations.systemConfigDirs )
    {
        const QString file = dir + "/autostart/" + DESKTOP_FILE_NAME;
        if ( QFile::exists( file ) )
        {
            return file;
        }
    }
    return { };
}

// Whether a desktop entry asks not to be autostarted: Hidden=true (XDG Autostart spec: treat the
// entry as deleted) or X-GNOME-Autostart-enabled=false (what GNOME's own tools write).
bool
entryDisablesAutostart( const QString& path )
{
    QFile file( path );
    if ( !file.open( QIODevice::ReadOnly | QIODevice::Text ) )
    {
        spdlog::warn( "Cannot read autostart entry {}: {}", path.toStdString(), file.errorString().toStdString() );
        return false;
    }

    bool inDesktopEntry = false;
    while ( !file.atEnd() )
    {
        const QString line = QString::fromUtf8( file.readLine() ).trimmed();
        if ( line.startsWith( '[' ) )
        {
            inDesktopEntry = ( line == "[Desktop Entry]" );
            continue;
        }
        if ( !inDesktopEntry )
        {
            continue;
        }

        const qsizetype eq = line.indexOf( '=' );
        if ( eq < 0 )
        {
            continue;
        }
        const QString key = line.left( eq ).trimmed();
        const QString value = line.mid( eq + 1 ).trimmed();
        if ( key == "Hidden" && value.compare( "true", Qt::CaseInsensitive ) == 0 )
        {
            return true;
        }
        if ( key == "X-GNOME-Autostart-enabled" && value.compare( "false", Qt::CaseInsensitive ) == 0 )
        {
            return true;
        }
    }
    return false;
}

[[nodiscard]] bool
writeUserEntry( const Locations& locations, bool hidden )
{
    if ( locations.userConfigDir.isEmpty() )
    {
        spdlog::error( "No user config directory; cannot change autostart" );
        return false;
    }

    const QString dir = locations.userConfigDir + "/autostart";
    if ( !QDir().mkpath( dir ) )
    {
        spdlog::error( "Cannot create directory {}", dir.toStdString() );
        return false;
    }

    QByteArray content = "[Desktop Entry]\n"
                         "Type=Application\n"
                         "Name=Archer\n"
                         "Exec=archer\n";
    if ( hidden )
    {
        content += "Hidden=true\n";
    }
    else
    {
        content += "Icon=archer\n"
                   "Comment=ALG Welcome and onboarding utility\n"
                   "Terminal=false\n";
    }

    const QString path = userAutostartFile( locations );
    QSaveFile file( path );
    if ( !file.open( QIODevice::WriteOnly | QIODevice::Text ) || file.write( content ) != content.size()
         || !file.commit() )
    {
        spdlog::error( "Cannot write {}: {}", path.toStdString(), file.errorString().toStdString() );
        return false;
    }
    return true;
}

}  // namespace

Locations
defaultLocations()
{
    Locations locations;
    locations.userConfigDir = QStandardPaths::writableLocation( QStandardPaths::GenericConfigLocation );
    // standardLocations() lists the writable (user) location first, then $XDG_CONFIG_DIRS.
    locations.systemConfigDirs = QStandardPaths::standardLocations( QStandardPaths::GenericConfigLocation );
    locations.systemConfigDirs.removeAll( locations.userConfigDir );
    return locations;
}

bool
isAutostartEnabled( const Locations& locations )
{
    const QString userFile = userAutostartFile( locations );
    if ( !locations.userConfigDir.isEmpty() && QFile::exists( userFile ) )
    {
        return !entryDisablesAutostart( userFile );
    }

    const QString systemFile = systemAutostartFile( locations );
    return !systemFile.isEmpty() && !entryDisablesAutostart( systemFile );
}

bool
isAutostartEnabled()
{
    return isAutostartEnabled( defaultLocations() );
}

bool
toggleAutostart( bool enable, const Locations& locations )
{
    if ( !enable )
    {
        // Always write the override, even if nothing would autostart right now, so the choice
        // survives a system entry appearing later (e.g. the package being installed).
        if ( !writeUserEntry( locations, true ) )
        {
            return false;
        }
        spdlog::info( "Autostart disabled" );
        return true;
    }

    const QString systemFile = systemAutostartFile( locations );
    if ( systemFile.isEmpty() || entryDisablesAutostart( systemFile ) )
    {
        // No usable system entry (e.g. a /usr/local install): the user entry must do the job.
        if ( !writeUserEntry( locations, false ) )
        {
            return false;
        }
    }
    else
    {
        // Fall back to the system entry by removing the user's override.
        const QString userFile = userAutostartFile( locations );
        if ( !locations.userConfigDir.isEmpty() && QFile::exists( userFile ) )
        {
            QFile file( userFile );
            if ( !file.remove() )
            {
                spdlog::error( "Cannot remove {}: {}", userFile.toStdString(), file.errorString().toStdString() );
                return false;
            }
        }
    }
    spdlog::info( "Autostart enabled" );
    return true;
}

bool
toggleAutostart( bool enable )
{
    return toggleAutostart( enable, defaultLocations() );
}

}  // namespace Autostart
