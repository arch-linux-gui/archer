#include "kde.h"

#include <spdlog/spdlog.h>

#include <QFile>
#include <QStandardPaths>
#include <QTextStream>

#include <algorithm>

namespace Themes
{

namespace
{

// Plasma's built-in defaults for a key no config file sets.
constexpr const char* PLASMA_DEFAULT_COLOR_SCHEME = "BreezeLight";

bool
isQogirScheme( const QString& scheme )
{
    return scheme.startsWith( "Qogir", Qt::CaseInsensitive );
}

// kdeglobals stores colors as "r,g,b".
std::optional< bool >
isDarkColor( const std::optional< QString >& rgb )
{
    if ( !rgb )
    {
        return std::nullopt;
    }
    const auto parts = rgb->split( ',' );
    if ( parts.size() < 3 )
    {
        return std::nullopt;
    }
    const int red = parts[ 0 ].trimmed().toInt();
    const int green = parts[ 1 ].trimmed().toInt();
    const int blue = parts[ 2 ].trimmed().toInt();
    // HSL lightness, as QColor::lightness() computes it (QtCore only, so no QColor here).
    const int lightness = ( std::max( { red, green, blue } ) + std::min( { red, green, blue } ) ) / 2;
    return lightness < 128;
}

}  // namespace

// Breeze values match Plasma's own look-and-feel defaults
// (/usr/share/plasma/look-and-feel/org.kde.breeze{,dark}.desktop/contents/defaults).
// clang-format off
const KDETheme::PresetConfig KDETheme::DEFAULT_LIGHT_CONFIG = {
    "org.kde.breeze.desktop", "BreezeLight", "Breeze", "default",
    "org.kde.breeze", "Breeze", "breeze", "breeze_cursors"
};

const KDETheme::PresetConfig KDETheme::DEFAULT_DARK_CONFIG = {
    "org.kde.breezedark.desktop", "BreezeDark", "Breeze", "default",
    "org.kde.breeze", "Breeze", "breeze-dark", "breeze_cursors"
};

// The Qogir color schemes, Aurorae decorations and Plasma style come from alg-plasma-settings
// (/etc/skel/.local/share), Tela-circle from tela-circle-icon, the cursors from mcmojave-cursors.
// There is no Qogir-light Plasma style, so both use Qogir-dark (a dark panel on the light look).
const KDETheme::PresetConfig KDETheme::ALG_LIGHT_CONFIG = {
    "", "Qogirlight", "Breeze", "Qogir-dark",
    "org.kde.kwin.aurorae.v2", "__aurorae__svg__Qogir-light-circle", "Tela-circle", "mcmojave-cursors"
};

const KDETheme::PresetConfig KDETheme::ALG_DARK_CONFIG = {
    "", "Qogirdark", "Breeze", "Qogir-dark",
    "org.kde.kwin.aurorae.v2", "__aurorae__svg__Qogir-dark-circle", "Tela-circle-dark", "mcmojave-cursors"
};
// clang-format on

const KDETheme::PresetConfig*
KDETheme::configFor( const QString& id )
{
    if ( id == "default-light" )
    {
        return &DEFAULT_LIGHT_CONFIG;
    }
    if ( id == "default-dark" )
    {
        return &DEFAULT_DARK_CONFIG;
    }
    if ( id == "alg-light" )
    {
        return &ALG_LIGHT_CONFIG;
    }
    if ( id == "alg-dark" )
    {
        return &ALG_DARK_CONFIG;
    }
    return nullptr;
}

KDETheme::Locations
KDETheme::Locations::forCurrentUser()
{
    Locations result;
    auto dirs = QStandardPaths::standardLocations( QStandardPaths::GenericConfigLocation );
    result.configDir = QStandardPaths::writableLocation( QStandardPaths::GenericConfigLocation );
    dirs.removeAll( result.configDir );
    result.systemConfigDirs = dirs;
    return result;
}

KDETheme::KDETheme( Locations configLocations )
    : locations( std::move( configLocations ) )
{
}

std::optional< QString >
KDETheme::readConfigValue( const QString& configFile, const QString& group, const QString& key )
{
    QFile file( configFile );
    if ( !file.open( QIODevice::ReadOnly | QIODevice::Text ) )
    {
        return std::nullopt;
    }

    const QString wantedGroup = '[' + group + ']';
    QTextStream in( &file );
    QString currentGroup;

    while ( !in.atEnd() )
    {
        const QString line = in.readLine().trimmed();
        if ( line.isEmpty() || line.startsWith( '#' ) )
        {
            continue;
        }
        if ( line.startsWith( '[' ) )
        {
            currentGroup = line;
            continue;
        }
        if ( currentGroup != wantedGroup )
        {
            continue;
        }

        const auto equals = line.indexOf( '=' );
        if ( equals < 0 )
        {
            continue;
        }
        QString name = line.left( equals ).trimmed();
        // KConfig flags such as "Key[$i]" or "Key[$e]"; localized "Key[de]" entries are other keys.
        if ( name.endsWith( ']' ) && name.contains( "[$" ) )
        {
            name = name.left( name.indexOf( "[$" ) ).trimmed();
        }
        if ( name == key )
        {
            return line.mid( equals + 1 ).trimmed();
        }
    }
    return std::nullopt;
}

QStringList
KDETheme::cascade( const QString& name ) const
{
    // Plasma 6 writes a global theme's values to kdedefaults/, below the user's own settings.
    QStringList files { locations.configDir + '/' + name, locations.configDir + "/kdedefaults/" + name };
    for ( const auto& dir : locations.systemConfigDirs )
    {
        files << dir + '/' + name;
    }
    return files;
}

std::optional< QString >
KDETheme::readCascade( const QString& name, const QString& group, const QString& key ) const
{
    for ( const auto& file : cascade( name ) )
    {
        if ( auto value = readConfigValue( file, group, key ) )
        {
            return value;
        }
    }
    return std::nullopt;
}

QVector< ThemePreset >
KDETheme::availablePresets() const
{
    return {
        { "default-light", tr( "Breeze Light" ), tr( "KDE Defaults" ), false, ":/previews/kde-default-light.png" },
        { "default-dark", tr( "Breeze Dark" ), tr( "KDE Defaults" ), true, ":/previews/kde-default-dark.png" },
        { "alg-light", tr( "Qogir Light" ), tr( "ALG Themes" ), false, ":/previews/kde-alg-light.png" },
        { "alg-dark", tr( "Qogir Dark" ), tr( "ALG Themes" ), true, ":/previews/kde-alg-dark.png" },
    };
}

QString
KDETheme::algThemeNote() const
{
    return tr( "Includes McMojave cursors and Tela Circle icons." );
}

CurrentTheme
KDETheme::currentTheme() const
{
    // The color scheme decides: it is what every preset sets and what the user sees most. The
    // [KDE] LookAndFeelPackage key only records the last global theme applied, which the ALG
    // presets don't change, so it goes stale (A1).
    const auto colorScheme
        = readCascade( "kdeglobals", "General", "ColorScheme" ).value_or( PLASMA_DEFAULT_COLOR_SCHEME );
    spdlog::debug( "Current KDE color scheme: {}", colorScheme.toStdString() );

    if ( isQogirScheme( colorScheme ) )
    {
        const bool dark = colorScheme.contains( "dark", Qt::CaseInsensitive );
        return { dark ? "alg-dark" : "alg-light", dark };
    }
    if ( colorScheme == "BreezeDark" )
    {
        return { "default-dark", true };
    }
    if ( colorScheme == "BreezeLight" || colorScheme == "Breeze" )
    {
        return { "default-light", false };
    }

    // Some other scheme: no preset is active. Its window color says whether it's dark.
    const auto windowDark = isDarkColor( readCascade( "kdeglobals", "Colors:Window", "BackgroundNormal" ) );
    return { QString(), windowDark.value_or( isDarkTheme( colorScheme ) ) };
}

QString
KDETheme::program( const QString& name ) const
{
    return locations.programDir.isEmpty() ? name : locations.programDir + '/' + name;
}

QString
KDETheme::lookAndFeelTool() const
{
    // Plasma 6 name first; lookandfeeltool is the older alias of the same tool.
    const QStringList searchPaths
        = locations.programDir.isEmpty() ? QStringList() : QStringList { locations.programDir };
    for ( const QString name : { "plasma-apply-lookandfeel", "lookandfeeltool" } )
    {
        const auto path = QStandardPaths::findExecutable( name, searchPaths );
        if ( !path.isEmpty() )
        {
            return path;
        }
    }
    return program( "plasma-apply-lookandfeel" );
}

QString
KDETheme::changeIconsTool() const
{
    // Arch packages this at /usr/lib/plasma-changeicons rather than /usr/bin, so PATH resolution
    // never finds it. Try the known location first and fall back to PATH for other packaging.
    if ( locations.programDir.isEmpty() )
    {
        static const QString knownPath = "/usr/lib/plasma-changeicons";
        return QFile::exists( knownPath ) ? knownPath : QString( "plasma-changeicons" );
    }
    return program( "plasma-changeicons" );
}

CommandResult
KDETheme::writeConfig( const QString& file, const QString& group, const QString& key, const QString& value ) const
{
    // --notify sends KConfig's change signal, so running apps that watch the key update now, as
    // they do when System Settings changes it.
    return runCommand(
        program( "kwriteconfig6" ),
        { "--file", locations.configDir + '/' + file, "--group", group, "--key", key, "--notify", value } );
}

ApplyResult
KDETheme::applyPreset( const QString& id ) const
{
    ApplyResult result;
    const auto* config = configFor( id );
    if ( !config )
    {
        spdlog::warn( "Unknown KDE theme preset: {}", id.toStdString() );
        result.record( tr( "theme preset" ), { false, { }, QStringLiteral( "unknown preset %1" ).arg( id ) } );
        return result;
    }

    // Never --resetLayout: that would throw away the user's panels and widgets.
    if ( !config->lookAndFeel.isEmpty() )
    {
        result.record( tr( "global theme" ),
                       runCommand( lookAndFeelTool(), { "--apply", config->lookAndFeel }, 60000 ) );
    }

    result.record( tr( "color scheme" ), runCommand( program( "plasma-apply-colorscheme" ), { config->colorScheme } ) );
    result.record( tr( "application style" ), writeConfig( "kdeglobals", "KDE", "widgetStyle", config->widgetStyle ) );
    result.record( tr( "Plasma style" ),
                   runCommand( program( "plasma-apply-desktoptheme" ), { config->plasmaTheme } ) );

    // The decoration engine (library) has to be set together with the theme, otherwise switching
    // between Breeze and an Aurorae theme silently does nothing.
    result.record( tr( "window decorations" ),
                   writeConfig( "kwinrc", "org.kde.kdecoration2", "library", config->decorationLibrary ) );
    result.record( tr( "window decorations" ),
                   writeConfig( "kwinrc", "org.kde.kdecoration2", "theme", config->decorationTheme ) );
    // Only makes the running KWin pick it up now; the setting itself is already written.
    result.record( tr( "window decorations" ),
                   runCommand( program( "qdbus6" ), { "org.kde.KWin", "/KWin", "reconfigure" } ),
                   true );

    // plasma-changeicons writes kdeglobals [Icons] Theme itself and then tells running apps to
    // reload their icons. It does neither when kdeglobals already names the theme, so the key must
    // not be written before it runs: running apps would never hear of the change.
    auto icons = runCommand( changeIconsTool(), { config->iconTheme } );
    if ( !icons.ok )
    {
        spdlog::warn( "plasma-changeicons failed ({}), writing the icon theme directly", icons.error.toStdString() );
        icons = writeConfig( "kdeglobals", "Icons", "Theme", config->iconTheme );
    }
    result.record( tr( "icons" ), icons );

    result.record( tr( "cursors" ), runCommand( program( "plasma-apply-cursortheme" ), { config->cursorTheme } ) );

    if ( result.ok() )
    {
        spdlog::info( "KDE theme changed to preset: {}", id.toStdString() );
    }
    else
    {
        spdlog::error( "KDE theme preset {} applied with {} failed step(s), first: {}",
                       id.toStdString(),
                       result.failures,
                       result.error.toStdString() );
    }
    return result;
}

}  // namespace Themes
