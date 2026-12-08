#ifndef THEMES_XFCE_H
#define THEMES_XFCE_H

#include "../Themes.h"

#include <QCoreApplication>

namespace Themes
{

// XFCE theme manager
class XFCETheme : public ThemeManager
{
    Q_DECLARE_TR_FUNCTIONS( XFCETheme )

public:
    // `xfconfQueryProgram` is the program to run; tests pass a fake one.
    explicit XFCETheme( QString xfconfQueryProgram = QStringLiteral( "xfconf-query" ) );

    QVector< ThemePreset > availablePresets() const override;
    QString algThemeNote() const override;
    [[nodiscard]] CurrentTheme currentTheme() const override;
    [[nodiscard]] ApplyResult applyPreset( const QString& id ) const override;

private:
    struct ThemeConfig
    {
        QString gtk;  // xsettings /Net/ThemeName
        QString icons;  // xsettings /Net/IconThemeName
        QString cursor;  // xsettings /Gtk/CursorThemeName
        QString windowManager;  // xfwm4 /general/theme
    };

    static const ThemeConfig DEFAULT_LIGHT_THEME;
    static const ThemeConfig DEFAULT_DARK_THEME;
    static const ThemeConfig ALG_LIGHT_THEME;
    static const ThemeConfig ALG_DARK_THEME;

    static const ThemeConfig* configFor( const QString& id );

    QString getXfconfValue( const QString& channel, const QString& propertyPath ) const;
    CommandResult setXfconfValue( const QString& channel, const QString& propertyPath, const QString& value ) const;

    QString xfconfQuery;
};

}  // namespace Themes

#endif  // THEMES_XFCE_H
