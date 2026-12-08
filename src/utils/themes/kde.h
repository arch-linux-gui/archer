#ifndef THEMES_KDE_H
#define THEMES_KDE_H

#include "../Themes.h"

#include <QCoreApplication>
#include <QStringList>
#include <optional>

namespace Themes
{

// KDE Plasma theme manager
class KDETheme : public ThemeManager
{
    Q_DECLARE_TR_FUNCTIONS( KDETheme )

public:
    // Where the configuration lives and where the Plasma tools are. Injectable so tests can point
    // it at fixture files and fake programs instead of the live desktop.
    struct Locations
    {
        QString configDir;  // the user's config dir ($XDG_CONFIG_HOME, usually ~/.config)
        QStringList systemConfigDirs;  // $XDG_CONFIG_DIRS (usually /etc/xdg), lowest priority
        QString programDir;  // directory holding the Plasma tools; empty means search PATH

        static Locations forCurrentUser();
    };

    explicit KDETheme( Locations configLocations = Locations::forCurrentUser() );

    QVector< ThemePreset > availablePresets() const override;
    QString algThemeNote() const override;
    [[nodiscard]] CurrentTheme currentTheme() const override;
    [[nodiscard]] ApplyResult applyPreset( const QString& id ) const override;

    // Reads `key` from `[group]` of a KConfig-style file: nullopt if the file, group or key is
    // missing. Public and static so tests can exercise the parser directly.
    static std::optional< QString >
    readConfigValue( const QString& configFile, const QString& group, const QString& key );

private:
    // Every setting System Settings' Appearance page exposes, applied explicitly per preset.
    // The default presets also apply Plasma's own global theme (look-and-feel package) first,
    // but in Plasma 6 that only writes ~/.config/kdedefaults/, which any explicit user setting
    // (e.g. an earlier ALG preset's color scheme) still overrides.
    struct PresetConfig
    {
        QString lookAndFeel;  // global theme package; empty for the ALG presets (no package)
        QString colorScheme;  // plasma-apply-colorscheme argument (kdeglobals [General])
        QString widgetStyle;  // kdeglobals [KDE] widgetStyle
        QString plasmaTheme;  // plasma-apply-desktoptheme argument (plasmarc [Theme] name)
        QString decorationLibrary;  // kwinrc [org.kde.kdecoration2] library
        QString decorationTheme;  // kwinrc [org.kde.kdecoration2] theme
        QString iconTheme;  // kdeglobals [Icons] Theme
        QString cursorTheme;  // plasma-apply-cursortheme argument (kcminputrc [Mouse])
    };

    static const PresetConfig DEFAULT_LIGHT_CONFIG;
    static const PresetConfig DEFAULT_DARK_CONFIG;
    static const PresetConfig ALG_LIGHT_CONFIG;
    static const PresetConfig ALG_DARK_CONFIG;

    static const PresetConfig* configFor( const QString& id );

    // The config files KConfig would merge for `name`, highest priority first.
    QStringList cascade( const QString& name ) const;
    std::optional< QString > readCascade( const QString& name, const QString& group, const QString& key ) const;

    QString program( const QString& name ) const;
    QString lookAndFeelTool() const;
    QString changeIconsTool() const;
    CommandResult
    writeConfig( const QString& file, const QString& group, const QString& key, const QString& value ) const;

    Locations locations;
};

}  // namespace Themes

#endif  // THEMES_KDE_H
