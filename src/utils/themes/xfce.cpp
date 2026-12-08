#include "xfce.h"

#include <spdlog/spdlog.h>

namespace Themes
{

// Qogir comes from alg-qogir-theme (GTK and xfwm4 themes), Tela-circle from tela-circle-icon,
// the cursors from mcmojave-cursors. xfwm4 has no Adwaita theme, so the defaults use its own
// "Default" window theme.
const XFCETheme::ThemeConfig XFCETheme::DEFAULT_LIGHT_THEME = { "Adwaita", "Adwaita", "default", "Default" };
const XFCETheme::ThemeConfig XFCETheme::DEFAULT_DARK_THEME = { "Adwaita-dark", "Adwaita", "default", "Default" };
const XFCETheme::ThemeConfig XFCETheme::ALG_LIGHT_THEME
    = { "Qogir-Light", "Tela-circle", "mcmojave-cursors", "Qogir-Light" };
const XFCETheme::ThemeConfig XFCETheme::ALG_DARK_THEME
    = { "Qogir-Dark", "Tela-circle-dark", "mcmojave-cursors", "Qogir-Dark" };

const XFCETheme::ThemeConfig*
XFCETheme::configFor( const QString& id )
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

XFCETheme::XFCETheme( QString xfconfQueryProgram )
    : xfconfQuery( std::move( xfconfQueryProgram ) )
{
}

QString
XFCETheme::getXfconfValue( const QString& channel, const QString& propertyPath ) const
{
    const auto result = runCommand( xfconfQuery, { "-c", channel, "-p", propertyPath }, 5000 );
    return result.ok ? result.output : QString();
}

CommandResult
XFCETheme::setXfconfValue( const QString& channel, const QString& propertyPath, const QString& value ) const
{
    // --create: the property may not exist yet on a fresh profile; -t is required with it.
    return runCommand( xfconfQuery, { "-c", channel, "-p", propertyPath, "--create", "-t", "string", "-s", value } );
}

QVector< ThemePreset >
XFCETheme::availablePresets() const
{
    return {
        { "default-light", tr( "Adwaita Light" ), tr( "Xfce Defaults" ), false, ":/previews/xfce-default-light.png" },
        { "default-dark", tr( "Adwaita Dark" ), tr( "Xfce Defaults" ), true, ":/previews/xfce-default-dark.png" },
        { "alg-light", tr( "Qogir Light" ), tr( "ALG Themes" ), false, ":/previews/xfce-alg-light.png" },
        { "alg-dark", tr( "Qogir Dark" ), tr( "ALG Themes" ), true, ":/previews/xfce-alg-dark.png" },
    };
}

QString
XFCETheme::algThemeNote() const
{
    return tr( "Includes McMojave cursors and Tela Circle icons." );
}

CurrentTheme
XFCETheme::currentTheme() const
{
    const auto theme = getXfconfValue( "xsettings", "/Net/ThemeName" );
    spdlog::debug( "Current XFCE Theme: {}", theme.toStdString() );
    if ( theme.isEmpty() )
    {
        return { QString(), true, false };
    }

    const bool alg = theme.contains( "qogir", Qt::CaseInsensitive );
    const bool dark = isDarkTheme( theme );

    if ( alg )
    {
        return { dark ? "alg-dark" : "alg-light", dark };
    }
    return { dark ? "default-dark" : "default-light", dark };
}

ApplyResult
XFCETheme::applyPreset( const QString& id ) const
{
    ApplyResult result;
    const auto* config = configFor( id );
    if ( !config )
    {
        spdlog::warn( "Unknown XFCE theme preset: {}", id.toStdString() );
        result.record( tr( "theme preset" ), { false, { }, QStringLiteral( "unknown preset %1" ).arg( id ) } );
        return result;
    }

    result.record( tr( "GTK theme" ), setXfconfValue( "xsettings", "/Net/ThemeName", config->gtk ) );
    result.record( tr( "icons" ), setXfconfValue( "xsettings", "/Net/IconThemeName", config->icons ) );
    result.record( tr( "cursors" ), setXfconfValue( "xsettings", "/Gtk/CursorThemeName", config->cursor ) );
    result.record( tr( "window decorations" ), setXfconfValue( "xfwm4", "/general/theme", config->windowManager ) );

    if ( result.ok() )
    {
        spdlog::info( "XFCE theme changed to preset: {}", id.toStdString() );
    }
    else
    {
        spdlog::error( "XFCE theme preset {} applied with {} failed step(s), first: {}",
                       id.toStdString(),
                       result.failures,
                       result.error.toStdString() );
    }
    return result;
}

}  // namespace Themes
