#include "utils/Autostart.h"

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <unistd.h>

namespace
{

// A fake $XDG_CONFIG_DIRS (one system dir) and $XDG_CONFIG_HOME inside a temporary directory, so
// no test touches the real /etc/xdg or home directory.
struct FakeConfig
{
    QTemporaryDir root;
    Autostart::Locations locations;

    FakeConfig()
    {
        REQUIRE( root.isValid() );
        locations.systemConfigDirs = { root.filePath( "etc-xdg" ) };
        locations.userConfigDir = root.filePath( "home-config" );
        REQUIRE( QDir().mkpath( locations.systemConfigDirs.first() ) );
        REQUIRE( QDir().mkpath( locations.userConfigDir ) );
    }

    QString systemFile() const { return locations.systemConfigDirs.first() + "/autostart/archer.desktop"; }
    QString userFile() const { return locations.userConfigDir + "/autostart/archer.desktop"; }
};

void
writeFile( const QString& path, const QByteArray& content )
{
    REQUIRE( QDir().mkpath( QFileInfo( path ).absolutePath() ) );
    QFile file( path );
    REQUIRE( file.open( QIODevice::WriteOnly ) );
    REQUIRE( file.write( content ) == content.size() );
}

QByteArray
readFile( const QString& path )
{
    QFile file( path );
    REQUIRE( file.open( QIODevice::ReadOnly ) );
    return file.readAll();
}

const QByteArray SYSTEM_ENTRY = "[Desktop Entry]\nType=Application\nName=Archer\nExec=archer\n";

}  // namespace

TEST_CASE( "Autostart is disabled when there is neither a system nor a user entry", "[autostart]" )
{
    FakeConfig config;
    CHECK_FALSE( Autostart::isAutostartEnabled( config.locations ) );
}

TEST_CASE( "Autostart is enabled by the system entry alone", "[autostart]" )
{
    FakeConfig config;
    writeFile( config.systemFile(), SYSTEM_ENTRY );
    CHECK( Autostart::isAutostartEnabled( config.locations ) );
}

TEST_CASE( "Disabling writes a Hidden=true override and leaves the system entry alone", "[autostart]" )
{
    FakeConfig config;
    writeFile( config.systemFile(), SYSTEM_ENTRY );

    REQUIRE( Autostart::toggleAutostart( false, config.locations ) );

    REQUIRE( QFile::exists( config.userFile() ) );
    const QByteArray override = readFile( config.userFile() );
    CHECK( override.startsWith( "[Desktop Entry]\n" ) );
    CHECK( override.contains( "\nType=Application\n" ) );
    CHECK( override.contains( "\nName=" ) );
    CHECK( override.contains( "\nExec=" ) );
    CHECK( override.contains( "\nHidden=true\n" ) );
    CHECK_FALSE( Autostart::isAutostartEnabled( config.locations ) );
    CHECK( readFile( config.systemFile() ) == SYSTEM_ENTRY );
}

TEST_CASE( "Disabling creates the user autostart directory if it is missing", "[autostart]" )
{
    FakeConfig config;
    REQUIRE_FALSE( QDir( config.locations.userConfigDir + "/autostart" ).exists() );

    REQUIRE( Autostart::toggleAutostart( false, config.locations ) );
    CHECK( QFile::exists( config.userFile() ) );
    CHECK_FALSE( Autostart::isAutostartEnabled( config.locations ) );
}

TEST_CASE( "Enabling removes the user override when a system entry exists", "[autostart]" )
{
    FakeConfig config;
    writeFile( config.systemFile(), SYSTEM_ENTRY );
    REQUIRE( Autostart::toggleAutostart( false, config.locations ) );
    REQUIRE_FALSE( Autostart::isAutostartEnabled( config.locations ) );

    REQUIRE( Autostart::toggleAutostart( true, config.locations ) );
    CHECK_FALSE( QFile::exists( config.userFile() ) );
    CHECK( Autostart::isAutostartEnabled( config.locations ) );
    CHECK( QFile::exists( config.systemFile() ) );
}

TEST_CASE( "Enabling without a system entry writes a full user entry", "[autostart]" )
{
    FakeConfig config;

    REQUIRE( Autostart::toggleAutostart( true, config.locations ) );

    REQUIRE( QFile::exists( config.userFile() ) );
    const QByteArray entry = readFile( config.userFile() );
    CHECK( entry.contains( "\nType=Application\n" ) );
    CHECK( entry.contains( "\nExec=archer\n" ) );
    CHECK_FALSE( entry.contains( "Hidden" ) );
    CHECK( Autostart::isAutostartEnabled( config.locations ) );

    // And it can be turned off again.
    REQUIRE( Autostart::toggleAutostart( false, config.locations ) );
    CHECK_FALSE( Autostart::isAutostartEnabled( config.locations ) );
}

TEST_CASE( "An override with X-GNOME-Autostart-enabled=false counts as disabled", "[autostart]" )
{
    FakeConfig config;
    writeFile( config.systemFile(), SYSTEM_ENTRY );
    writeFile( config.userFile(), SYSTEM_ENTRY + "X-GNOME-Autostart-enabled=false\n" );
    CHECK_FALSE( Autostart::isAutostartEnabled( config.locations ) );

    REQUIRE( Autostart::toggleAutostart( true, config.locations ) );
    CHECK( Autostart::isAutostartEnabled( config.locations ) );
}

TEST_CASE( "Hidden in a group other than [Desktop Entry] is ignored", "[autostart]" )
{
    FakeConfig config;
    writeFile( config.userFile(), SYSTEM_ENTRY + "\n[Desktop Action foo]\nName=Foo\nHidden=true\n" );
    CHECK( Autostart::isAutostartEnabled( config.locations ) );
}

TEST_CASE( "A system entry in a later XDG config dir still counts", "[autostart]" )
{
    FakeConfig config;
    const QString second = config.root.filePath( "second-xdg" );
    config.locations.systemConfigDirs.append( second );
    writeFile( second + "/autostart/archer.desktop", SYSTEM_ENTRY );

    CHECK( Autostart::isAutostartEnabled( config.locations ) );
    REQUIRE( Autostart::toggleAutostart( false, config.locations ) );
    CHECK_FALSE( Autostart::isAutostartEnabled( config.locations ) );
}

TEST_CASE( "Toggling fails cleanly when the user config dir is not writable", "[autostart]" )
{
    if ( geteuid() == 0 )
    {
        SKIP( "root ignores directory permissions" );
    }

    FakeConfig config;
    writeFile( config.systemFile(), SYSTEM_ENTRY );
    const QFileDevice::Permissions readOnly = QFileDevice::ReadOwner | QFileDevice::ExeOwner;
    const QFileDevice::Permissions writable = readOnly | QFileDevice::WriteOwner;

    SECTION( "disable, no autostart dir yet" )
    {
        REQUIRE( QFile::setPermissions( config.locations.userConfigDir, readOnly ) );
        CHECK_FALSE( Autostart::toggleAutostart( false, config.locations ) );
        CHECK( Autostart::isAutostartEnabled( config.locations ) );
        REQUIRE( QFile::setPermissions( config.locations.userConfigDir, writable ) );
    }

    SECTION( "enable cannot remove the override" )
    {
        REQUIRE( Autostart::toggleAutostart( false, config.locations ) );
        const QString autostartDir = config.locations.userConfigDir + "/autostart";
        REQUIRE( QFile::setPermissions( autostartDir, readOnly ) );
        CHECK_FALSE( Autostart::toggleAutostart( true, config.locations ) );
        CHECK_FALSE( Autostart::isAutostartEnabled( config.locations ) );
        REQUIRE( QFile::setPermissions( autostartDir, writable ) );
    }

    SECTION( "no user config dir at all" )
    {
        config.locations.userConfigDir.clear();
        CHECK_FALSE( Autostart::toggleAutostart( false, config.locations ) );
    }
}
