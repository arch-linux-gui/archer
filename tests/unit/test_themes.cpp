#include "utils/Themes.h"
#include "utils/themes/gnome.h"
#include "utils/themes/kde.h"
#include "utils/themes/xfce.h"

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTextStream>

namespace
{

const QString FIXTURES = QStringLiteral( ARCHER_TEST_FIXTURES_DIR ) + "/kde";

// A KDETheme reading `userDir` (and optionally `systemDir`) and running no real programs.
Themes::KDETheme
kdeWithConfig( const QString& userDir, const QString& systemDir = QString() )
{
    Themes::KDETheme::Locations locations;
    locations.configDir = userDir;
    if ( !systemDir.isEmpty() )
    {
        locations.systemConfigDirs = { systemDir };
    }
    locations.programDir = "/nonexistent/archer-test-programs";
    return Themes::KDETheme( locations );
}

QString
shellQuote( const QString& text )
{
    QString quoted = text;
    quoted.replace( '\'', "'\\''" );
    return '\'' + quoted + '\'';
}

// Writes an executable shell script `dir/name` that appends its name and arguments to `log` (one
// line per call), runs `body` (e.g. to print output) and exits with `exitCode`.
void
writeFakeProgram( const QString& dir,
                  const QString& name,
                  const QString& log,
                  int exitCode = 0,
                  const QString& body = { } )
{
    const QString path = dir + '/' + name;
    QFile file( path );
    REQUIRE( file.open( QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text ) );
    QTextStream out( &file );
    out << "#!/bin/sh\n"
        << "{ printf '%s' " << shellQuote( name ) << "; for a in \"$@\"; do printf ' %s' \"$a\"; done; echo; } >> "
        << shellQuote( log ) << "\n"
        << body << "\n"
        << "exit " << exitCode << "\n";
    out.flush();
    file.close();
    REQUIRE( QFile::setPermissions( path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner ) );
}

QStringList
readLog( const QString& log )
{
    QFile file( log );
    if ( !file.open( QIODevice::ReadOnly | QIODevice::Text ) )
    {
        return { };
    }
    return QString::fromUtf8( file.readAll() ).split( '\n', Qt::SkipEmptyParts );
}

// A temp dir with fake versions of every Plasma tool the KDE manager runs.
struct FakeKde
{
    QTemporaryDir dir;
    QString bin;
    QString config;
    QString log;

    explicit FakeKde( const QStringList& omit = { } )
    {
        REQUIRE( dir.isValid() );
        bin = dir.filePath( "bin" );
        config = dir.filePath( "config" );
        log = dir.filePath( "calls.log" );
        REQUIRE( QDir().mkpath( bin ) );
        REQUIRE( QDir().mkpath( config ) );
        for ( const QString name : { "plasma-apply-lookandfeel",
                                     "plasma-apply-colorscheme",
                                     "plasma-apply-desktoptheme",
                                     "plasma-apply-cursortheme",
                                     "kwriteconfig6",
                                     "qdbus6",
                                     "plasma-changeicons" } )
        {
            if ( !omit.contains( name ) )
            {
                writeFakeProgram( bin, name, log );
            }
        }
    }

    Themes::KDETheme theme() const
    {
        Themes::KDETheme::Locations locations;
        locations.configDir = config;
        locations.programDir = bin;
        return Themes::KDETheme( locations );
    }
};

void
checkFourStandardPresets( const QVector< Themes::ThemePreset >& presets, const QString& defaultFamily )
{
    REQUIRE( presets.size() == 4 );

    CHECK( presets[ 0 ].id == "default-light" );
    CHECK( presets[ 0 ].family == defaultFamily );
    CHECK_FALSE( presets[ 0 ].isDark );

    CHECK( presets[ 1 ].id == "default-dark" );
    CHECK( presets[ 1 ].family == defaultFamily );
    CHECK( presets[ 1 ].isDark );

    CHECK( presets[ 2 ].id == "alg-light" );
    CHECK( presets[ 2 ].family == "ALG Themes" );
    CHECK_FALSE( presets[ 2 ].isDark );

    CHECK( presets[ 3 ].id == "alg-dark" );
    CHECK( presets[ 3 ].family == "ALG Themes" );
    CHECK( presets[ 3 ].isDark );
}

void
checkPreviewPaths( const QVector< Themes::ThemePreset >& presets, const QString& desktop )
{
    for ( const auto& preset : presets )
    {
        CHECK( preset.preview == QString( ":/previews/%1-%2.png" ).arg( desktop, preset.id ) );
    }
}

}  // namespace

TEST_CASE( "isDarkTheme recognizes dark theme name keywords", "[themes]" )
{
    CHECK( Themes::isDarkTheme( "BreezeDark" ) );
    CHECK( Themes::isDarkTheme( "prefer-dark" ) );
    CHECK( Themes::isDarkTheme( "Orchis-Dark" ) );
    CHECK_FALSE( Themes::isDarkTheme( "Breeze" ) );
    CHECK_FALSE( Themes::isDarkTheme( "Adwaita" ) );
}

// --- runCommand ---

TEST_CASE( "runCommand reports success and output", "[themes][command]" )
{
    QTemporaryDir dir;
    REQUIRE( dir.isValid() );
    writeFakeProgram( dir.path(), "ok", dir.filePath( "log" ), 0, "echo '  hello  '" );

    const auto result = Themes::runCommand( dir.filePath( "ok" ), { "a b", "--", "c" } );
    CHECK( result.ok );
    CHECK( result.output == "hello" );
    CHECK( result.error.isEmpty() );
    // Arguments arrive as given: no shell splitting.
    CHECK( readLog( dir.filePath( "log" ) ) == QStringList { "ok a b -- c" } );
}

TEST_CASE( "runCommand reports a missing program", "[themes][command]" )
{
    const auto result = Themes::runCommand( "/nonexistent/archer-no-such-program", { } );
    CHECK_FALSE( result.ok );
    CHECK( result.error.contains( "could not be started" ) );
}

TEST_CASE( "runCommand reports a non-zero exit code with the first stderr line", "[themes][command]" )
{
    QTemporaryDir dir;
    REQUIRE( dir.isValid() );
    writeFakeProgram( dir.path(), "fail", dir.filePath( "log" ), 3, "echo 'first problem' >&2; echo 'second' >&2" );

    const auto result = Themes::runCommand( dir.filePath( "fail" ), { } );
    CHECK_FALSE( result.ok );
    CHECK( result.error.contains( "exited with code 3" ) );
    CHECK( result.error.contains( "first problem" ) );
    CHECK_FALSE( result.error.contains( "second" ) );
}

TEST_CASE( "runCommand reports a crash", "[themes][command]" )
{
    QTemporaryDir dir;
    REQUIRE( dir.isValid() );
    writeFakeProgram( dir.path(), "crash", dir.filePath( "log" ), 0, "kill -SEGV $$" );

    const auto result = Themes::runCommand( dir.filePath( "crash" ), { } );
    CHECK_FALSE( result.ok );
    CHECK( result.error.contains( "crashed" ) );
}

TEST_CASE( "runCommand gives up on a program that hangs", "[themes][command]" )
{
    QTemporaryDir dir;
    REQUIRE( dir.isValid() );
    writeFakeProgram( dir.path(), "hang", dir.filePath( "log" ), 0, "exec sleep 10" );

    const auto result = Themes::runCommand( dir.filePath( "hang" ), { }, 200 );
    CHECK_FALSE( result.ok );
    CHECK( result.error.contains( "did not finish" ) );
}

TEST_CASE( "ApplyResult keeps the first required failure and ignores optional ones", "[themes][command]" )
{
    Themes::ApplyResult result;
    CHECK( result.ok() );
    result.record( "a", { true, { }, { } } );
    result.record( "b", { false, { }, "optional broke" }, true );
    CHECK( result.ok() );
    result.record( "c", { false, { }, "c broke" } );
    result.record( "d", { false, { }, "d broke" } );
    CHECK_FALSE( result.ok() );
    CHECK( result.failures == 2 );
    CHECK( result.failedStep == "c" );
    CHECK( result.error == "c broke" );
}

// --- KDE: config parsing and detection ---

TEST_CASE( "KDETheme::readConfigValue reads a key from the right group", "[themes][kde]" )
{
    const auto file = FIXTURES + "/alg-dark-stale-lookandfeel/kdeglobals";
    CHECK( Themes::KDETheme::readConfigValue( file, "General", "ColorScheme" ) == QString( "Qogirdark" ) );
    CHECK( Themes::KDETheme::readConfigValue( file, "KDE", "ColorScheme" ) == QString( "BreezeLight" ) );
    CHECK( Themes::KDETheme::readConfigValue( file, "KDE", "LookAndFeelPackage" )
           == QString( "org.kde.breezedark.desktop" ) );
    CHECK( Themes::KDETheme::readConfigValue( file, "Colors:Window", "BackgroundNormal" ) == QString( "47,52,63" ) );
    CHECK_FALSE( Themes::KDETheme::readConfigValue( file, "General", "NoSuchKey" ) );
    CHECK_FALSE( Themes::KDETheme::readConfigValue( file, "NoSuchGroup", "ColorScheme" ) );
    CHECK_FALSE( Themes::KDETheme::readConfigValue( "/nonexistent/kdeglobals", "General", "ColorScheme" ) );
}

TEST_CASE( "KDETheme::readConfigValue strips KConfig flags and skips localized keys", "[themes][kde]" )
{
    CHECK( Themes::KDETheme::readConfigValue( FIXTURES + "/flagged-key/kdeglobals", "General", "ColorScheme" )
           == QString( "Qogirdark" ) );
}

TEST_CASE( "KDE detection trusts ColorScheme over a stale LookAndFeelPackage (A1)", "[themes][kde]" )
{
    // Breeze Dark applied once, then an ALG preset: LookAndFeelPackage still says breezedark.
    const auto dark = kdeWithConfig( FIXTURES + "/alg-dark-stale-lookandfeel" ).currentTheme();
    CHECK( dark.presetId == "alg-dark" );
    CHECK( dark.dark );
    CHECK( dark.known );

    const auto light = kdeWithConfig( FIXTURES + "/alg-light-stale-lookandfeel" ).currentTheme();
    CHECK( light.presetId == "alg-light" );
    CHECK_FALSE( light.dark );

    const auto breeze = kdeWithConfig( FIXTURES + "/breeze-light-stale-lookandfeel" ).currentTheme();
    CHECK( breeze.presetId == "default-light" );
    CHECK_FALSE( breeze.dark );
}

TEST_CASE( "KDE detection reads the global theme's values from kdedefaults", "[themes][kde]" )
{
    const auto current = kdeWithConfig( FIXTURES + "/breeze-dark-from-kdedefaults" ).currentTheme();
    CHECK( current.presetId == "default-dark" );
    CHECK( current.dark );
}

TEST_CASE( "KDE detection falls back to Plasma's default Breeze Light without any config", "[themes][kde]" )
{
    const auto current = kdeWithConfig( FIXTURES + "/does-not-exist" ).currentTheme();
    CHECK( current.presetId == "default-light" );
    CHECK_FALSE( current.dark );
}

TEST_CASE( "KDE detection merges system config below the user's", "[themes][kde]" )
{
    CHECK( kdeWithConfig( FIXTURES + "/system-only/user", FIXTURES + "/system-only/xdg" ).currentPresetId()
           == "default-dark" );
    CHECK( kdeWithConfig( FIXTURES + "/user-overrides-system/user", FIXTURES + "/user-overrides-system/xdg" )
               .currentPresetId()
           == "alg-light" );
}

TEST_CASE( "KDE detection of a non-preset scheme matches no card but still knows light from dark", "[themes][kde]" )
{
    const auto dark = kdeWithConfig( FIXTURES + "/custom-dark" ).currentTheme();
    CHECK( dark.presetId.isEmpty() );
    CHECK( dark.dark );

    const auto light = kdeWithConfig( FIXTURES + "/custom-light" ).currentTheme();
    CHECK( light.presetId.isEmpty() );
    CHECK_FALSE( light.dark );
}

// --- KDE: applying ---

TEST_CASE( "KDE Breeze Dark applies Plasma's own defaults, global theme first", "[themes][kde]" )
{
    FakeKde fake;
    const auto result = fake.theme().applyPreset( "default-dark" );
    CHECK( result.ok() );

    const auto& c = fake.config;
    CHECK(
        readLog( fake.log )
        == QStringList {
            "plasma-apply-lookandfeel --apply org.kde.breezedark.desktop",
            "plasma-apply-colorscheme BreezeDark",
            "kwriteconfig6 --file " + c + "/kdeglobals --group KDE --key widgetStyle --notify Breeze",
            "plasma-apply-desktoptheme default",
            "kwriteconfig6 --file " + c + "/kwinrc --group org.kde.kdecoration2 --key library --notify org.kde.breeze",
            "kwriteconfig6 --file " + c + "/kwinrc --group org.kde.kdecoration2 --key theme --notify Breeze",
            "qdbus6 org.kde.KWin /KWin reconfigure",
            "plasma-changeicons breeze-dark",
            "plasma-apply-cursortheme breeze_cursors",
        } );
}

TEST_CASE( "KDE Breeze Light uses the light scheme, icons and the same cursors", "[themes][kde]" )
{
    FakeKde fake;
    CHECK( fake.theme().applyPreset( "default-light" ).ok() );

    const auto log = readLog( fake.log );
    CHECK( log.contains( "plasma-apply-lookandfeel --apply org.kde.breeze.desktop" ) );
    CHECK( log.contains( "plasma-apply-colorscheme BreezeLight" ) );
    CHECK( log.contains( "plasma-apply-desktoptheme default" ) );
    CHECK( log.contains( "plasma-changeicons breeze" ) );
    CHECK( log.contains( "plasma-apply-cursortheme breeze_cursors" ) );
}

TEST_CASE( "KDE never resets the Plasma layout", "[themes][kde]" )
{
    FakeKde fake;
    for ( const QString id : { "default-light", "default-dark", "alg-light", "alg-dark" } )
    {
        CHECK( fake.theme().applyPreset( id ).ok() );
    }
    CHECK_FALSE( readLog( fake.log ).join( '\n' ).contains( "resetLayout" ) );
}

TEST_CASE( "KDE falls back to lookandfeeltool when plasma-apply-lookandfeel is missing", "[themes][kde]" )
{
    FakeKde fake( { "plasma-apply-lookandfeel" } );
    writeFakeProgram( fake.bin, "lookandfeeltool", fake.log );
    CHECK( fake.theme().applyPreset( "default-light" ).ok() );
    CHECK( readLog( fake.log ).first() == "lookandfeeltool --apply org.kde.breeze.desktop" );
}

TEST_CASE( "KDE ALG presets set every part explicitly without a global theme", "[themes][kde]" )
{
    FakeKde fake;
    CHECK( fake.theme().applyPreset( "alg-dark" ).ok() );

    const auto& c = fake.config;
    CHECK( readLog( fake.log )
           == QStringList {
               "plasma-apply-colorscheme Qogirdark",
               "kwriteconfig6 --file " + c + "/kdeglobals --group KDE --key widgetStyle --notify Breeze",
               "plasma-apply-desktoptheme Qogir-dark",
               "kwriteconfig6 --file " + c
                   + "/kwinrc --group org.kde.kdecoration2 --key library --notify org.kde.kwin.aurorae.v2",
               "kwriteconfig6 --file " + c
                   + "/kwinrc --group org.kde.kdecoration2 --key theme --notify __aurorae__svg__Qogir-dark-circle",
               "qdbus6 org.kde.KWin /KWin reconfigure",
               "plasma-changeicons Tela-circle-dark",
               "plasma-apply-cursortheme mcmojave-cursors",
           } );

    CHECK( fake.theme().applyPreset( "alg-light" ).ok() );
    const auto log = readLog( fake.log );
    CHECK( log.contains( "plasma-apply-colorscheme Qogirlight" ) );
    CHECK( log.contains(
        "kwriteconfig6 --file " + c
        + "/kwinrc --group org.kde.kdecoration2 --key theme --notify __aurorae__svg__Qogir-light-circle" ) );
    CHECK( log.contains( "plasma-changeicons Tela-circle" ) );
}

TEST_CASE( "KDE leaves the icon setting to plasma-changeicons so running apps reload", "[themes][kde]" )
{
    // plasma-changeicons does nothing, not even tell running apps, when kdeglobals already names
    // the theme. Writing [Icons] Theme first meant the ALG presets' icons never changed live.
    FakeKde fake;
    for ( const QString id : { "default-light", "default-dark", "alg-light", "alg-dark" } )
    {
        CHECK( fake.theme().applyPreset( id ).ok() );
    }
    const auto log = readLog( fake.log );
    CHECK( log.filter( "plasma-changeicons " ).size() == 4 );
    CHECK( log.filter( "--group Icons" ).isEmpty() );
}

TEST_CASE( "KDE writes the icon theme itself when plasma-changeicons is unavailable", "[themes][kde]" )
{
    FakeKde fake( { "plasma-changeicons" } );
    CHECK( fake.theme().applyPreset( "alg-light" ).ok() );
    CHECK( readLog( fake.log )
               .contains( "kwriteconfig6 --file " + fake.config
                          + "/kdeglobals --group Icons --key Theme --notify Tela-circle" ) );

    // Both ways fail: only the icons step is reported.
    writeFakeProgram( fake.bin, "plasma-changeicons", fake.log, 1 );
    writeFakeProgram( fake.bin, "kwriteconfig6", fake.log, 0, "case \"$*\" in *'--group Icons'*) exit 1;; esac" );
    const auto result = fake.theme().applyPreset( "alg-dark" );
    CHECK_FALSE( result.ok() );
    CHECK( result.failures == 1 );
    CHECK( result.failedStep == "icons" );
}

TEST_CASE( "KDE apply names the first failed step and still runs the rest", "[themes][kde]" )
{
    FakeKde fake;
    writeFakeProgram( fake.bin, "plasma-apply-desktoptheme", fake.log, 255, "echo 'Could not find theme' >&2" );
    writeFakeProgram( fake.bin, "plasma-apply-cursortheme", fake.log, 255 );

    const auto result = fake.theme().applyPreset( "alg-light" );
    CHECK_FALSE( result.ok() );
    CHECK( result.failures == 2 );
    CHECK( result.failedStep == "Plasma style" );
    CHECK( result.error.contains( "Could not find theme" ) );
    CHECK( readLog( fake.log ).last() == "plasma-apply-cursortheme mcmojave-cursors" );
}

TEST_CASE( "KDE apply reports a missing tool", "[themes][kde]" )
{
    FakeKde fake( { "plasma-apply-colorscheme" } );
    const auto result = fake.theme().applyPreset( "alg-dark" );
    CHECK_FALSE( result.ok() );
    CHECK( result.failedStep == "color scheme" );
    CHECK( result.error.contains( "could not be started" ) );
}

TEST_CASE( "KDE apply doesn't fail when only the live refresh step fails", "[themes][kde]" )
{
    FakeKde fake;
    writeFakeProgram( fake.bin, "qdbus6", fake.log, 1 );
    CHECK( fake.theme().applyPreset( "default-dark" ).ok() );
}

TEST_CASE( "KDE apply rejects an unknown preset without running anything", "[themes][kde]" )
{
    FakeKde fake;
    CHECK_FALSE( fake.theme().applyPreset( "no-such-preset" ).ok() );
    CHECK( readLog( fake.log ).isEmpty() );
}

// --- GNOME ---

namespace
{

// A fake gsettings: `get` prints the given values, `set` on `failSchema` fails.
QString
writeFakeGsettings( const QString& dir,
                    const QString& log,
                    const QString& colorScheme,
                    const QString& gtkTheme,
                    const QString& failSchema = { } )
{
    const QString body
        = QString( "if [ \"$1\" = get ]; then case \"$3\" in color-scheme) echo \"'%1'\";; "
                   "gtk-theme) echo \"'%2'\";; esac; fi\n"
                   "if [ \"$1\" = set ] && [ \"$2\" = '%3' ]; then echo 'No such schema' >&2; exit 1; fi" )
              .arg( colorScheme, gtkTheme, failSchema );
    writeFakeProgram( dir, "gsettings", log, 0, body );
    return dir + "/gsettings";
}

}  // namespace

TEST_CASE( "GNOME detection reads color-scheme and gtk-theme", "[themes][gnome]" )
{
    QTemporaryDir dir;
    REQUIRE( dir.isValid() );
    const auto log = dir.filePath( "log" );

    CHECK(
        Themes::GNOMETheme( writeFakeGsettings( dir.path(), log, "prefer-dark", "Orchis-Red-Dark" ) ).currentPresetId()
        == "alg-dark" );
    CHECK( Themes::GNOMETheme( writeFakeGsettings( dir.path(), log, "default", "Orchis-Red-Light" ) ).currentPresetId()
           == "alg-light" );
    CHECK( Themes::GNOMETheme( writeFakeGsettings( dir.path(), log, "prefer-dark", "Adwaita-dark" ) ).currentPresetId()
           == "default-dark" );

    const auto light = Themes::GNOMETheme( writeFakeGsettings( dir.path(), log, "default", "Adwaita" ) ).currentTheme();
    CHECK( light.presetId == "default-light" );
    CHECK_FALSE( light.dark );
}

TEST_CASE( "GNOME detection without gsettings is unknown", "[themes][gnome]" )
{
    const auto current = Themes::GNOMETheme( "/nonexistent/gsettings" ).currentTheme();
    CHECK_FALSE( current.known );
    CHECK( current.presetId.isEmpty() );
}

TEST_CASE( "GNOME ALG dark sets icons, GTK, color scheme, cursors and shell", "[themes][gnome]" )
{
    QTemporaryDir dir;
    REQUIRE( dir.isValid() );
    const auto log = dir.filePath( "log" );
    const Themes::GNOMETheme theme( writeFakeGsettings( dir.path(), log, "default", "Adwaita" ) );

    CHECK( theme.applyPreset( "alg-dark" ).ok() );
    CHECK( readLog( log )
           == QStringList {
               "gsettings set org.gnome.desktop.interface icon-theme Tela-circle-dark",
               "gsettings set org.gnome.desktop.interface gtk-theme Orchis-Red-Dark",
               "gsettings set org.gnome.desktop.interface color-scheme prefer-dark",
               "gsettings set org.gnome.desktop.interface cursor-theme Vimix-cursors",
               "gsettings set org.gnome.shell.extensions.user-theme name Orchis-Red-Dark",
           } );
}

TEST_CASE( "GNOME without the user-theme extension: defaults succeed, ALG reports the shell", "[themes][gnome]" )
{
    QTemporaryDir dir;
    REQUIRE( dir.isValid() );
    const Themes::GNOMETheme theme( writeFakeGsettings(
        dir.path(), dir.filePath( "log" ), "default", "Adwaita", "org.gnome.shell.extensions.user-theme" ) );

    CHECK( theme.applyPreset( "default-light" ).ok() );

    const auto result = theme.applyPreset( "alg-light" );
    CHECK_FALSE( result.ok() );
    CHECK( result.failedStep == "shell theme" );
}

// --- XFCE ---

TEST_CASE( "XFCE detection reads the GTK theme", "[themes][xfce]" )
{
    QTemporaryDir dir;
    REQUIRE( dir.isValid() );
    const auto log = dir.filePath( "log" );

    writeFakeProgram( dir.path(), "xfconf-query", log, 0, "echo Qogir-Dark" );
    CHECK( Themes::XFCETheme( dir.filePath( "xfconf-query" ) ).currentPresetId() == "alg-dark" );

    writeFakeProgram( dir.path(), "xfconf-query", log, 0, "echo Adwaita" );
    CHECK( Themes::XFCETheme( dir.filePath( "xfconf-query" ) ).currentPresetId() == "default-light" );

    writeFakeProgram( dir.path(), "xfconf-query", log, 1 );
    CHECK_FALSE( Themes::XFCETheme( dir.filePath( "xfconf-query" ) ).currentTheme().known );
}

TEST_CASE( "XFCE presets set xsettings and the xfwm4 theme", "[themes][xfce]" )
{
    QTemporaryDir dir;
    REQUIRE( dir.isValid() );
    const auto log = dir.filePath( "log" );
    writeFakeProgram( dir.path(), "xfconf-query", log );
    const Themes::XFCETheme theme( dir.filePath( "xfconf-query" ) );

    CHECK( theme.applyPreset( "alg-light" ).ok() );
    CHECK( readLog( log )
           == QStringList {
               "xfconf-query -c xsettings -p /Net/ThemeName --create -t string -s Qogir-Light",
               "xfconf-query -c xsettings -p /Net/IconThemeName --create -t string -s Tela-circle",
               "xfconf-query -c xsettings -p /Gtk/CursorThemeName --create -t string -s mcmojave-cursors",
               "xfconf-query -c xfwm4 -p /general/theme --create -t string -s Qogir-Light",
           } );

    CHECK( theme.applyPreset( "default-dark" ).ok() );
    CHECK( readLog( log ).contains( "xfconf-query -c xfwm4 -p /general/theme --create -t string -s Default" ) );
}

TEST_CASE( "XFCE apply reports a failing xfconf-query", "[themes][xfce]" )
{
    QTemporaryDir dir;
    REQUIRE( dir.isValid() );
    writeFakeProgram( dir.path(), "xfconf-query", dir.filePath( "log" ), 1 );
    const auto result = Themes::XFCETheme( dir.filePath( "xfconf-query" ) ).applyPreset( "alg-dark" );
    CHECK_FALSE( result.ok() );
    CHECK( result.failures == 4 );
    CHECK( result.failedStep == "GTK theme" );
}

// --- Presets and dispatch ---

TEST_CASE( "getThemeManager dispatches to the right implementation per desktop environment", "[themes][dispatch]" )
{
    CHECK( dynamic_cast< Themes::KDETheme* >( Themes::getThemeManager( "kde" ).get() ) != nullptr );
    CHECK( dynamic_cast< Themes::GNOMETheme* >( Themes::getThemeManager( "gnome" ).get() ) != nullptr );
    CHECK( dynamic_cast< Themes::XFCETheme* >( Themes::getThemeManager( "xfce" ).get() ) != nullptr );
    CHECK( Themes::getThemeManager( "unknown-de" ) == nullptr );
}

TEST_CASE( "KDETheme::availablePresets offers Breeze and Qogir, light and dark", "[themes][kde]" )
{
    const auto presets = kdeWithConfig( FIXTURES ).availablePresets();
    checkFourStandardPresets( presets, "KDE Defaults" );
    checkPreviewPaths( presets, "kde" );

    CHECK( presets[ 0 ].displayName == "Breeze Light" );
    CHECK( presets[ 1 ].displayName == "Breeze Dark" );
    CHECK( presets[ 2 ].displayName == "Qogir Light" );
    CHECK( presets[ 3 ].displayName == "Qogir Dark" );
}

TEST_CASE( "GNOMETheme::availablePresets offers Adwaita and Orchis Red, light and dark", "[themes][gnome]" )
{
    const auto presets = Themes::GNOMETheme( "/nonexistent/gsettings" ).availablePresets();
    checkFourStandardPresets( presets, "GNOME Defaults" );
    checkPreviewPaths( presets, "gnome" );

    CHECK( presets[ 0 ].displayName == "Adwaita Light" );
    CHECK( presets[ 1 ].displayName == "Adwaita Dark" );
    CHECK( presets[ 2 ].displayName == "Orchis Red Light" );
    CHECK( presets[ 3 ].displayName == "Orchis Red Dark" );
}

TEST_CASE( "XFCETheme::availablePresets offers Adwaita and Qogir, light and dark", "[themes][xfce]" )
{
    const auto presets = Themes::XFCETheme( "/nonexistent/xfconf-query" ).availablePresets();
    checkFourStandardPresets( presets, "Xfce Defaults" );
    checkPreviewPaths( presets, "xfce" );

    CHECK( presets[ 0 ].displayName == "Adwaita Light" );
    CHECK( presets[ 1 ].displayName == "Adwaita Dark" );
    CHECK( presets[ 2 ].displayName == "Qogir Light" );
    CHECK( presets[ 3 ].displayName == "Qogir Dark" );
}

TEST_CASE( "ALG theme note names the cursor theme each desktop's ALG presets apply", "[themes]" )
{
    CHECK( kdeWithConfig( FIXTURES ).algThemeNote() == "Includes McMojave cursors and Tela Circle icons." );
    CHECK( Themes::GNOMETheme().algThemeNote() == "Includes Vimix cursors and Tela Circle icons." );
    CHECK( Themes::XFCETheme().algThemeNote() == "Includes McMojave cursors and Tela Circle icons." );
}
