#include "utils/Updates.h"

#include <catch2/catch_test_macros.hpp>

#include "HelperCommands.h"

#include <string>
#include <vector>

namespace
{

std::vector< std::string >
toStd( const QStringList& list )
{
    std::vector< std::string > out;
    for ( const auto& s : list )
    {
        out.push_back( s.toStdString() );
    }
    return out;
}

}  // namespace

TEST_CASE( "Updates::updateArgs asks archer-helper for a full system upgrade", "[updates]" )
{
    CHECK( Updates::updateArgs() == QStringList { "system-update" } );
    const auto parsed = HelperCommands::parseArguments( toStd( Updates::updateArgs() ) );
    REQUIRE( parsed.ok );
    CHECK( HelperCommands::pacmanArgv( parsed.request.verb )
           == std::vector< std::string > { "/usr/bin/pacman", "--noconfirm", "-Syu" } );
}

TEST_CASE( "Updates::syncArgs force-refreshes the databases and upgrades (never -Syy alone)", "[updates]" )
{
    CHECK( Updates::syncArgs() == QStringList { "refresh-update" } );
    const auto parsed = HelperCommands::parseArguments( toStd( Updates::syncArgs() ) );
    REQUIRE( parsed.ok );
    CHECK( HelperCommands::pacmanArgv( parsed.request.verb )
           == std::vector< std::string > { "/usr/bin/pacman", "--noconfirm", "-Syyu" } );
}

TEST_CASE( "Updates runs pkexec and the installed helper by absolute path", "[updates]" )
{
    CHECK( Updates::pkexecProgram() == "/usr/bin/pkexec" );
    CHECK( Updates::helperProgram().startsWith( '/' ) );
    CHECK( Updates::helperProgram().endsWith( "/archer-helper" ) );
}
