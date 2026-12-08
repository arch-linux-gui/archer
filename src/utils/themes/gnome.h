#ifndef THEMES_GNOME_H
#define THEMES_GNOME_H

#include "../Themes.h"

#include <QCoreApplication>

namespace Themes
{

// GNOME theme manager
class GNOMETheme : public ThemeManager
{
    Q_DECLARE_TR_FUNCTIONS( GNOMETheme )

public:
    // `gsettingsProgram` is the program to run; tests pass a fake one.
    explicit GNOMETheme( QString gsettingsProgram = QStringLiteral( "gsettings" ) );

    QVector< ThemePreset > availablePresets() const override;
    QString algThemeNote() const override;
    [[nodiscard]] CurrentTheme currentTheme() const override;
    [[nodiscard]] ApplyResult applyPreset( const QString& id ) const override;

private:
    struct ThemeConfig
    {
        QString icons;
        QString shell;
        QString gtk;
        QString colorScheme;
        QString cursor;
    };

    static const ThemeConfig DEFAULT_LIGHT_THEME;
    static const ThemeConfig DEFAULT_DARK_THEME;
    static const ThemeConfig ALG_LIGHT_THEME;
    static const ThemeConfig ALG_DARK_THEME;

    static const ThemeConfig* configFor( const QString& id );

    QString getGSetting( const QString& schema, const QString& key ) const;
    CommandResult setGSetting( const QString& schema, const QString& key, const QString& value ) const;

    QString gsettings;
};

}  // namespace Themes

#endif  // THEMES_GNOME_H
