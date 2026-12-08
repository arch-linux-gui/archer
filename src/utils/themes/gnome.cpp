#include "gnome.h"

#include <spdlog/spdlog.h>

namespace Themes
{

namespace
{

constexpr const char* INTERFACE_SCHEMA = "org.gnome.desktop.interface";
constexpr const char* USER_THEME_SCHEMA = "org.gnome.shell.extensions.user-theme";

}  // namespace

// Orchis comes from orchis-theme-git, Tela-circle from tela-circle-icon, the cursors from
// vimix-cursors (all in alg-repo and the GNOME ISO's package list).
const GNOMETheme::ThemeConfig GNOMETheme::DEFAULT_LIGHT_THEME = { "Adwaita", "", "Adwaita", "prefer-light", "Adwaita" };

const GNOMETheme::ThemeConfig GNOMETheme::DEFAULT_DARK_THEME
    = { "Adwaita", "", "Adwaita-dark", "prefer-dark", "Adwaita" };

const GNOMETheme::ThemeConfig GNOMETheme::ALG_LIGHT_THEME
    = { "Tela-circle", "Orchis-Red-Light", "Orchis-Red-Light", "prefer-light", "Vimix-cursors" };

const GNOMETheme::ThemeConfig GNOMETheme::ALG_DARK_THEME
    = { "Tela-circle-dark", "Orchis-Red-Dark", "Orchis-Red-Dark", "prefer-dark", "Vimix-cursors" };

const GNOMETheme::ThemeConfig*
GNOMETheme::configFor( const QString& id )
{
    if ( id == "default-light" )
    {
        return &DEFAULT_LIGHT_THEME;
    }
    if ( id == "default-dark" )
    {
        return &DEFAULT_DARK_THEME;
    }
    if ( id == "alg-light" )
    {
        return &ALG_LIGHT_THEME;
    }
    if ( id == "alg-dark" )
    {
        return &ALG_DARK_THEME;
    }
    return nullptr;
}

GNOMETheme::GNOMETheme( QString gsettingsProgram )
    : gsettings( std::move( gsettingsProgram ) )
{
}

QString
GNOMETheme::getGSetting( const QString& schema, const QString& key ) const
{
    const auto result = runCommand( gsettings, { "get", schema, key }, 5000 );
    if ( !result.ok )
    {
        return QString();
    }
    auto output = result.output;
    // gsettings prints strings GVariant-quoted: 'Adwaita'
    output.remove( '\'' );
    output.remove( '\"' );
    return output;
}

CommandResult
GNOMETheme::setGSetting( const QString& schema, const QString& key, const QString& value ) const
{
    return runCommand( gsettings, { "set", schema, key, value } );
}

QVector< ThemePreset >
GNOMETheme::availablePresets() const
{
    return {
        { "default-light", tr( "Adwaita Light" ), tr( "GNOME Defaults" ), false, ":/previews/gnome-default-light.png" },
        { "default-dark", tr( "Adwaita Dark" ), tr( "GNOME Defaults" ), true, ":/previews/gnome-default-dark.png" },
        { "alg-light", tr( "Orchis Red Light" ), tr( "ALG Themes" ), false, ":/previews/gnome-alg-light.png" },
        { "alg-dark", tr( "Orchis Red Dark" ), tr( "ALG Themes" ), true, ":/previews/gnome-alg-dark.png" },
    };
}

QString
GNOMETheme::algThemeNote() const
{
    return tr( "Includes Vimix cursors and Tela Circle icons." );
}

CurrentTheme
GNOMETheme::currentTheme() const
{
    const auto colorScheme = getGSetting( INTERFACE_SCHEMA, "color-scheme" );
    const auto gtkTheme = getGSetting( INTERFACE_SCHEMA, "gtk-theme" );
    spdlog::debug( "Current GNOME color scheme: {}, GTK theme: {}", colorScheme.toStdString(), gtkTheme.toStdString() );
    if ( colorScheme.isEmpty() && gtkTheme.isEmpty() )
    {
        return { QString(), true, false };
    }

    const auto& theme = !colorScheme.isEmpty() ? colorScheme : gtkTheme;
    const bool alg = gtkTheme.contains( "orchis", Qt::CaseInsensitive );
    const bool dark = isDarkTheme( theme );

    if ( alg )
    {
        return { dark ? "alg-dark" : "alg-light", dark };
    }
    return { dark ? "default-dark" : "default-light", dark };
}

ApplyResult
GNOMETheme::applyPreset( const QString& id ) const
{
    ApplyResult result;
    const auto* config = configFor( id );
    if ( !config )
    {
        spdlog::warn( "Unknown GNOME theme preset: {}", id.toStdString() );
        result.record( tr( "theme preset" ), { false, { }, QStringLiteral( "unknown preset %1" ).arg( id ) } );
        return result;
    }

    result.record( tr( "icons" ), setGSetting( INTERFACE_SCHEMA, "icon-theme", config->icons ) );
    // GTK theme for legacy (GTK 3) applications
    result.record( tr( "GTK theme" ), setGSetting( INTERFACE_SCHEMA, "gtk-theme", config->gtk ) );
    result.record( tr( "color scheme" ), setGSetting( INTERFACE_SCHEMA, "color-scheme", config->colorScheme ) );
    result.record( tr( "cursors" ), setGSetting( INTERFACE_SCHEMA, "cursor-theme", config->cursor ) );

    // Shell theme (needs the user-theme extension); empty resets to the built-in default. Without
    // the extension's schema that reset can't run but isn't needed either, so only the ALG presets
    // (which name a shell theme) fail on it.
    result.record(
        tr( "shell theme" ), setGSetting( USER_THEME_SCHEMA, "name", config->shell ), config->shell.isEmpty() );

    if ( result.ok() )
    {
        spdlog::info( "GNOME theme changed to preset: {}", id.toStdString() );
    }
    else
    {
        spdlog::error( "GNOME theme preset {} applied with {} failed step(s), first: {}",
                       id.toStdString(),
                       result.failures,
                       result.error.toStdString() );
    }
    return result;
}

}  // namespace Themes
