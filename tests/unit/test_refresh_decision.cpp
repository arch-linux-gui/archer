#include "RefreshDecision.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using HelperCommands::DatabaseRefresh;
using HelperCommands::decideDatabaseRefresh;
using HelperCommands::TimedFile;
using Files = std::vector< TimedFile >;

namespace
{

TimedFile
at( const std::string& path, int hours )
{
    return { path, std::chrono::hours( 1000 + hours ) };
}

// Config files written at hour 0, databases synced at hours 10 and 11.
const Files kConfigs
    = { at( "/etc/pacman.conf", 0 ), at( "/etc/pacman.d/chaotic-mirrorlist", 0 ), at( "/etc/pacman.d/mirrorlist", 0 ) };
const Files kDatabases = { at( "/var/lib/pacman/sync/core.db", 10 ), at( "/var/lib/pacman/sync/extra.db", 11 ) };

Files
withChanged( Files files, const std::string& path, int hours )
{
    for ( auto& file : files )
    {
        if ( file.path == path )
        {
            file = at( path, hours );
        }
    }
    return files;
}

// A fresh directory standing in for / (etc/pacman.conf, etc/pacman.d, var/lib/pacman/sync),
// removed again afterwards.
class FakeRoot
{
public:
    FakeRoot()
    {
        std::string tmpl = ( fs::temp_directory_path() / "archer-refresh-XXXXXX" ).string();
        if ( ::mkdtemp( tmpl.data() ) != nullptr )
        {
            root = tmpl;
        }
    }
    FakeRoot( const FakeRoot& ) = delete;
    FakeRoot& operator=( const FakeRoot& ) = delete;
    FakeRoot( FakeRoot&& ) = delete;
    FakeRoot& operator=( FakeRoot&& ) = delete;
    ~FakeRoot()
    {
        if ( !root.empty() )
        {
            std::error_code ec;
            fs::remove_all( root, ec );
        }
    }

    [[nodiscard]] bool ok() const { return !root.empty(); }

    [[nodiscard]] fs::path pacmanConf() const { return root / "etc/pacman.conf"; }
    [[nodiscard]] fs::path mirrorlistDir() const { return root / "etc/pacman.d"; }
    [[nodiscard]] fs::path syncDir() const { return root / "var/lib/pacman/sync"; }

    // Creates root/relative with an mtime `hours` from now. Its ctime is always now: a file's
    // ctime can't be set, so a file written later counts as changed later.
    void file( const std::string& relative, int hours ) const
    {
        const fs::path path = root / relative;
        fs::create_directories( path.parent_path() );
        std::ofstream( path ) << "x\n";
        fs::last_write_time( path, fs::file_time_type::clock::now() + std::chrono::hours( hours ) );
    }

    // Config files whose mtime is days old, then databases written now whose mtime is weeks
    // old (pacman gives a database the server's Last-Modified time).
    void standardSystem() const
    {
        file( "etc/pacman.conf", -24 * 3 );
        file( "etc/pacman.d/mirrorlist", -24 * 3 );
        file( "etc/pacman.d/chaotic-mirrorlist", -24 * 3 );
        file( "var/lib/pacman/sync/core.db", -24 * 30 );
        file( "var/lib/pacman/sync/extra.db", -24 * 30 );
    }

    [[nodiscard]] HelperCommands::RefreshDecision decide() const
    {
        return decideDatabaseRefresh( pacmanConf(), mirrorlistDir(), syncDir() );
    }

private:
    fs::path root;
};

}  // namespace

// The rule itself, with explicit times.

TEST_CASE( "No databases force a database refresh", "[helper][refresh]" )
{
    CHECK( decideDatabaseRefresh( kConfigs, { } ).refresh == DatabaseRefresh::Forced );
    CHECK( decideDatabaseRefresh( { }, { } ).refresh == DatabaseRefresh::Forced );
}

TEST_CASE( "Databases synced after every config change mean a normal refresh", "[helper][refresh]" )
{
    const auto decision = decideDatabaseRefresh( kConfigs, kDatabases );
    CHECK( decision.refresh == DatabaseRefresh::Normal );
    CHECK_FALSE( decision.readError );
    CHECK_FALSE( decision.reason.empty() );

    // Changed at the same time as the oldest database: not after it.
    CHECK( decideDatabaseRefresh( withChanged( kConfigs, "/etc/pacman.d/mirrorlist", 10 ), kDatabases ).refresh
           == DatabaseRefresh::Normal );
    CHECK( decideDatabaseRefresh( { }, kDatabases ).refresh == DatabaseRefresh::Normal );
}

TEST_CASE( "A mirrorlist changed after the oldest database forces a refresh", "[helper][refresh]" )
{
    // After core.db (10), before extra.db (11).
    Files configs = kConfigs;
    configs[ 2 ].changed = kDatabases[ 0 ].changed + std::chrono::minutes( 30 );

    const auto decision = decideDatabaseRefresh( configs, kDatabases );
    CHECK( decision.refresh == DatabaseRefresh::Forced );
    CHECK_FALSE( decision.readError );
    CHECK( decision.reason.find( "/etc/pacman.d/mirrorlist" ) != std::string::npos );
    CHECK( decision.reason.find( "core.db" ) != std::string::npos );
    CHECK( decision.reason.find( "pacman.conf" ) == std::string::npos );
}

TEST_CASE( "A changed pacman.conf or chaotic-mirrorlist forces a refresh", "[helper][refresh]" )
{
    for ( const char* path : { "/etc/pacman.conf", "/etc/pacman.d/chaotic-mirrorlist" } )
    {
        INFO( path );
        const auto decision = decideDatabaseRefresh( withChanged( kConfigs, path, 20 ), kDatabases );
        CHECK( decision.refresh == DatabaseRefresh::Forced );
        CHECK( decision.reason.find( path ) != std::string::npos );
    }
}

// Reading the files.

TEST_CASE( "A missing sync directory forces a database refresh", "[helper][refresh][fs]" )
{
    const FakeRoot fake;
    REQUIRE( fake.ok() );
    fake.file( "etc/pacman.conf", -24 );
    fake.file( "etc/pacman.d/mirrorlist", -24 );

    const auto decision = fake.decide();
    CHECK( decision.refresh == DatabaseRefresh::Forced );
    CHECK_FALSE( decision.readError );
}

TEST_CASE( "A sync directory without databases forces a database refresh", "[helper][refresh][fs]" )
{
    const FakeRoot fake;
    REQUIRE( fake.ok() );
    fake.file( "etc/pacman.conf", -24 );
    fs::create_directories( fake.syncDir() );
    CHECK( fake.decide().refresh == DatabaseRefresh::Forced );

    // Signatures, file lists, download leftovers and directories are not databases.
    fake.file( "var/lib/pacman/sync/core.db.sig", -24 );
    fake.file( "var/lib/pacman/sync/core.files", -24 );
    fake.file( "var/lib/pacman/sync/download-abc123.part", -24 );
    fs::create_directories( fake.syncDir() / "extra.db" );
    CHECK( fake.decide().refresh == DatabaseRefresh::Forced );
}

TEST_CASE( "Databases written after the config files mean a normal refresh, whatever their mtime",
           "[helper][refresh][fs]" )
{
    const FakeRoot fake;
    REQUIRE( fake.ok() );
    fake.standardSystem();

    const auto decision = fake.decide();
    CHECK( decision.refresh == DatabaseRefresh::Normal );
    CHECK_FALSE( decision.readError );
}

TEST_CASE( "A mirrorlist, chaotic-mirrorlist or pacman.conf changed after the sync forces a refresh",
           "[helper][refresh][fs]" )
{
    for ( const char* relative : { "etc/pacman.d/mirrorlist", "etc/pacman.d/chaotic-mirrorlist", "etc/pacman.conf" } )
    {
        INFO( relative );
        const FakeRoot fake;
        REQUIRE( fake.ok() );
        fake.standardSystem();
        fake.file( relative, 1 );

        const auto decision = fake.decide();
        CHECK( decision.refresh == DatabaseRefresh::Forced );
        CHECK_FALSE( decision.readError );
        CHECK( decision.reason.find( relative ) != std::string::npos );
    }
}

TEST_CASE( "Changed files in pacman.d that pacman doesn't read as mirrorlists are ignored", "[helper][refresh][fs]" )
{
    const FakeRoot fake;
    REQUIRE( fake.ok() );
    fake.standardSystem();
    fake.file( "etc/pacman.d/mirrorlist.bak", 1 );
    fake.file( "etc/pacman.d/mirrorlist.pacnew", 1 );
    fake.file( "etc/pacman.d/gnupg/pubring.gpg", 1 );
    fake.file( "etc/pacman.d/hooks/foo.hook", 1 );
    fake.file( "etc/pacman.d/.archer-tmp-abc123", 1 );
    fs::create_directories( fake.mirrorlistDir() / "old-mirrorlist" );
    fs::last_write_time( fake.mirrorlistDir() / "old-mirrorlist",
                         fs::file_time_type::clock::now() + std::chrono::hours( 1 ) );

    CHECK( fake.decide().refresh == DatabaseRefresh::Normal );
}

TEST_CASE( "Missing config files are ignored", "[helper][refresh][fs]" )
{
    const FakeRoot fake;
    REQUIRE( fake.ok() );
    fake.file( "var/lib/pacman/sync/core.db", -24 * 30 );

    // Neither pacman.conf nor pacman.d exist.
    const auto decision = fake.decide();
    CHECK( decision.refresh == DatabaseRefresh::Normal );
    CHECK_FALSE( decision.readError );

    // Only pacman.conf is missing; a changed mirrorlist is still noticed.
    fake.file( "etc/pacman.d/mirrorlist", 1 );
    CHECK( fake.decide().refresh == DatabaseRefresh::Forced );
}

TEST_CASE( "A sync directory that can't be read falls back to a normal refresh", "[helper][refresh][fs]" )
{
    const FakeRoot fake;
    REQUIRE( fake.ok() );
    fake.standardSystem();
    fake.file( "etc/pacman.conf", 1 );
    // A regular file where the directory should be: listing it fails (ENOTDIR).
    fake.file( "var/lib/pacman/not-a-dir", 0 );

    const auto decision
        = decideDatabaseRefresh( fake.pacmanConf(), fake.mirrorlistDir(), fake.syncDir().parent_path() / "not-a-dir" );
    CHECK( decision.refresh == DatabaseRefresh::Normal );
    CHECK( decision.readError );
    CHECK( decision.reason.find( "not-a-dir" ) != std::string::npos );
}
