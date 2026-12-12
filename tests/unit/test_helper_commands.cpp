#include "HelperCommands.h"
#include "HelperProtocol.h"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using HelperCommands::parseArguments;
using HelperCommands::Verb;
using Args = std::vector< std::string >;

namespace
{

Args
mirrorlistWith( const std::string& option, const std::string& value )
{
    return { "update-mirrorlist", "--country", "Germany", option, value };
}

}  // namespace

TEST_CASE( "archer-helper accepts system-update and nothing after it", "[helper][parse]" )
{
    const auto update = parseArguments( { "system-update" } );
    REQUIRE( update.ok );
    CHECK( update.request.verb == Verb::SystemUpdate );

    CHECK_FALSE( parseArguments( { "system-update", "--overwrite=*" } ).ok );
    CHECK_FALSE( parseArguments( { "system-update", "" } ).ok );
}

TEST_CASE( "archer-helper upgrades with -Syu, or -Syyu when it forces a refresh, never -Sy alone", "[helper][parse]" )
{
    using HelperCommands::DatabaseRefresh;
    CHECK( HelperCommands::pacmanArgv( DatabaseRefresh::Normal ) == Args { "/usr/bin/pacman", "--noconfirm", "-Syu" } );
    CHECK( HelperCommands::pacmanArgv( DatabaseRefresh::Forced )
           == Args { "/usr/bin/pacman", "--noconfirm", "-Syyu" } );
}

TEST_CASE( "archer-helper rejects missing and unknown verbs", "[helper][parse]" )
{
    CHECK_FALSE( parseArguments( { } ).ok );
    CHECK_FALSE( parseArguments( { "" } ).ok );
    CHECK_FALSE( parseArguments( { "remove" } ).ok );
    CHECK_FALSE( parseArguments( { "System-Update" } ).ok );
    CHECK_FALSE( parseArguments( { "--system-update" } ).ok );
    CHECK_FALSE( parseArguments( { "system-update;reboot" } ).ok );
    // Removed: the helper decides on a forced refresh itself (RefreshDecision.h).
    CHECK_FALSE( parseArguments( { "refresh-update" } ).ok );
    CHECK_FALSE( parseArguments( { "system-update", "--force-refresh" } ).ok );
    CHECK_FALSE( parseArguments( { "system-update", "-y" } ).ok );
    // archer installs nothing itself: Explorer installs drivers.
    CHECK_FALSE( parseArguments( { "install-drivers", "--install", "intel-ucode" } ).ok );
    CHECK_FALSE( parseArguments( { "/usr/bin/pacman", "-Syu" } ).ok );
}

TEST_CASE( "archer-helper builds reflector's argv for a valid mirrorlist request", "[helper][parse]" )
{
    const auto parsed = parseArguments( { "update-mirrorlist",
                                          "--country",
                                          "Germany",
                                          "--country",
                                          "United States",
                                          "--country",
                                          "Germany",
                                          "--protocol",
                                          "https",
                                          "--protocol",
                                          "http",
                                          "--sort",
                                          "score",
                                          "--latest",
                                          "20",
                                          "--download-timeout",
                                          "60" } );
    REQUIRE( parsed.ok );
    CHECK( parsed.request.verb == Verb::UpdateMirrorlist );

    const auto argv = HelperCommands::reflectorArgv( parsed.request.mirrorlist, "/etc/pacman.d/.tmp" );
    CHECK( argv
           == Args { "/usr/bin/reflector",
                     "--country",
                     "Germany,United States",
                     "--protocol",
                     "https,http",
                     "--latest",
                     "20",
                     "--sort",
                     "score",
                     "--download-timeout",
                     "60",
                     "--save",
                     "/etc/pacman.d/.tmp",
                     "--verbose" } );
}

TEST_CASE( "No reflector value can be read as an option or an @file", "[helper][parse]" )
{
    // reflector's parser reads any argument starting with '@' as a file of more arguments, so a
    // value starting with '@' would be an arbitrary read as root; one starting with '-' would be
    // a new option. Every value position in the argv must start with neither.
    for ( const char* country : { "@etc/shadow", "-x", "--save", "@", "-" } )
    {
        INFO( country );
        CHECK_FALSE( parseArguments( { "update-mirrorlist", "--country", country } ).ok );
    }

    const auto parsed = parseArguments( { "update-mirrorlist",
                                          "--country",
                                          "Germany",
                                          "--country",
                                          "United States",
                                          "--protocol",
                                          "https",
                                          "--sort",
                                          "rate",
                                          "--latest",
                                          "5",
                                          "--download-timeout",
                                          "10" } );
    REQUIRE( parsed.ok );
    const auto argv = HelperCommands::reflectorArgv( parsed.request.mirrorlist, "/etc/pacman.d/.tmp" );
    for ( std::size_t i = 1; i < argv.size(); ++i )
    {
        INFO( argv[ i ] );
        CHECK( argv[ i ].front() != '@' );
        const bool isOption = argv[ i ].rfind( "--", 0 ) == 0;
        if ( !isOption )
        {
            CHECK( argv[ i ].front() != '-' );
        }
    }
}

TEST_CASE( "archer-helper fills defaults for omitted mirrorlist options", "[helper][parse]" )
{
    const auto parsed = parseArguments( { "update-mirrorlist", "--country", "DE" } );
    REQUIRE( parsed.ok );
    const auto& options = parsed.request.mirrorlist;
    CHECK( options.countries == Args { "DE" } );
    CHECK( options.protocols == Args { "https" } );
    CHECK( options.sort == "rate" );
    CHECK( options.latest == 5 );
    CHECK( options.downloadTimeout == 10 );
}

TEST_CASE( "archer-helper requires a country for update-mirrorlist", "[helper][parse]" )
{
    CHECK_FALSE( parseArguments( { "update-mirrorlist" } ).ok );
    CHECK_FALSE( parseArguments( { "update-mirrorlist", "--protocol", "https" } ).ok );
}

TEST_CASE( "archer-helper rejects shell metacharacters and control characters in countries", "[helper][inject]" )
{
    const std::vector< std::string > bad = {
        "Germany;rm -rf /",
        "$(id)",
        "`id`",
        "Germany\nServer = http://evil",
        "Germany\r",
        "Germany,France",
        "Germany|sh",
        "Germany&",
        "Germany>x",
        "'Germany'",
        "\"Germany\"",
        "Germany\t",
        " Germany",
        "Germany ",
        "United  States",
        "-Germany",
        "--save=/etc/shadow",
        "Ger/many",
        "Ger\\many",
        "Deutschl\xC3\xA4nd",
        std::string( "Ger\0many", 8 ),
        std::string( 49, 'a' ),
        "",
    };
    for ( const auto& value : bad )
    {
        INFO( "country: " << value );
        CHECK_FALSE( HelperCommands::isValidCountry( value ) );
        CHECK_FALSE( parseArguments( { "update-mirrorlist", "--country", value } ).ok );
    }

    CHECK( HelperCommands::isValidCountry( "United Kingdom" ) );
    CHECK( HelperCommands::isValidCountry( "Bosnia and Herzegovina" ) );
    CHECK( HelperCommands::isValidCountry( "Guinea-Bissau" ) );
    CHECK( HelperCommands::isValidCountry( "Worldwide" ) );
    CHECK( HelperCommands::isValidCountry( "US" ) );
}

TEST_CASE( "archer-helper rejects option injection through values and option names", "[helper][inject]" )
{
    // An option where a value belongs is just an invalid value.
    CHECK_FALSE( parseArguments( { "update-mirrorlist", "--country", "--save=/etc/shadow" } ).ok );
    CHECK_FALSE( parseArguments( { "update-mirrorlist", "--country", "--save", "/etc/shadow" } ).ok );
    // Options the helper doesn't offer, in any spelling.
    CHECK_FALSE( parseArguments( mirrorlistWith( "--save", "/etc/shadow" ) ).ok );
    CHECK_FALSE( parseArguments( { "update-mirrorlist", "--country", "Germany", "--save=/etc/shadow" } ).ok );
    CHECK_FALSE( parseArguments( mirrorlistWith( "--include", ".*" ) ).ok );
    CHECK_FALSE( parseArguments( mirrorlistWith( "--url", "http://evil" ) ).ok );
    CHECK_FALSE( parseArguments( mirrorlistWith( "--country=Germany", "x" ) ).ok );
    CHECK_FALSE( parseArguments( mirrorlistWith( "--", "--save" ) ).ok );
    // An option with no value, or a trailing argument.
    CHECK_FALSE( parseArguments( { "update-mirrorlist", "--country" } ).ok );
    CHECK_FALSE( parseArguments( { "update-mirrorlist", "--country", "Germany", "--latest" } ).ok );
    CHECK_FALSE( parseArguments( { "update-mirrorlist", "--country", "Germany", "extra" } ).ok );
}

TEST_CASE( "archer-helper accepts only reflector's protocols and sort keys", "[helper][parse]" )
{
    for ( const char* protocol : { "https", "http" } )
    {
        CHECK( parseArguments( mirrorlistWith( "--protocol", protocol ) ).ok );
    }
    for ( const char* protocol : { "rsync", "ftp", "HTTPS", "file", "https,http", "https;id", "" } )
    {
        CHECK_FALSE( parseArguments( mirrorlistWith( "--protocol", protocol ) ).ok );
    }

    for ( const char* sort : { "age", "rate", "country", "score", "delay" } )
    {
        CHECK( parseArguments( mirrorlistWith( "--sort", sort ) ).ok );
    }
    for ( const char* sort : { "Rate", "size", "rate;id", "" } )
    {
        CHECK_FALSE( parseArguments( mirrorlistWith( "--sort", sort ) ).ok );
    }

    // --sort may only appear once.
    CHECK_FALSE( parseArguments( { "update-mirrorlist", "--country", "DE", "--sort", "age", "--sort", "rate" } ).ok );
}

TEST_CASE( "archer-helper keeps numbers in range and in plain decimal", "[helper][parse]" )
{
    using namespace HelperProtocol;

    CHECK( parseArguments( mirrorlistWith( "--latest", std::to_string( kLatestMin ) ) ).ok );
    CHECK( parseArguments( mirrorlistWith( "--latest", std::to_string( kLatestMax ) ) ).ok );
    CHECK( parseArguments( mirrorlistWith( "--download-timeout", std::to_string( kDownloadTimeoutMax ) ) ).ok );

    for ( const char* value :
          { "0", "101", "-1", "+5", "05", "5 ", " 5", "5\n", "0x10", "1e3", "99999999999999999999", "", "five" } )
    {
        INFO( "value: " << value );
        CHECK_FALSE( parseArguments( mirrorlistWith( "--latest", value ) ).ok );
    }
    CHECK_FALSE( parseArguments( mirrorlistWith( "--download-timeout", "0" ) ).ok );
    CHECK_FALSE( parseArguments( mirrorlistWith( "--download-timeout", "301" ) ).ok );

    CHECK_FALSE( parseArguments( { "update-mirrorlist", "--country", "DE", "--latest", "5", "--latest", "6" } ).ok );
}

TEST_CASE( "archer-helper only runs as root under pkexec", "[helper][invocation]" )
{
    CHECK( HelperCommands::checkInvocation( 0, "1000" ).empty() );
    CHECK_FALSE( HelperCommands::checkInvocation( 1000, "1000" ).empty() );
    CHECK_FALSE( HelperCommands::checkInvocation( 0, nullptr ).empty() );
    CHECK_FALSE( HelperCommands::checkInvocation( 0, "" ).empty() );
    CHECK_FALSE( HelperCommands::checkInvocation( 0, "1000;id" ).empty() );
}

TEST_CASE( "archer-helper passes on a clean environment", "[helper][env]" )
{
    CHECK( HelperCommands::cleanEnvironment( "de_DE.UTF-8" )
           == Args { "PATH=/usr/bin", "HOME=/root", "LANG=de_DE.UTF-8" } );
    CHECK( HelperCommands::sanitizedLang( nullptr ) == "C.UTF-8" );
    CHECK( HelperCommands::sanitizedLang( "C.UTF-8" ) == "C.UTF-8" );
    CHECK( HelperCommands::sanitizedLang( "sr_RS@latin" ) == "sr_RS@latin" );
    CHECK( HelperCommands::sanitizedLang( "" ) == "C.UTF-8" );
    CHECK( HelperCommands::sanitizedLang( "en_US.UTF-8\nLD_PRELOAD=/x" ) == "C.UTF-8" );
    CHECK( HelperCommands::sanitizedLang( "../../etc" ) == "C.UTF-8" );
    CHECK( HelperCommands::sanitizedLang( "en_US/../x" ) == "C.UTF-8" );
    CHECK( HelperCommands::sanitizedLang( "$(id)" ) == "C.UTF-8" );
}

TEST_CASE( "archer-helper only installs a mirrorlist with Server lines", "[helper][mirrorlist]" )
{
    CHECK( HelperCommands::mirrorlistHasServers( "# header\nServer = https://example.org/$repo/os/$arch\n" ) );
    CHECK( HelperCommands::mirrorlistHasServers( "  Server=https://example.org/$repo/os/$arch" ) );
    CHECK_FALSE( HelperCommands::mirrorlistHasServers( "" ) );
    CHECK_FALSE( HelperCommands::mirrorlistHasServers( "# Server = https://example.org/\n" ) );
    CHECK_FALSE( HelperCommands::mirrorlistHasServers( "# Arch Linux mirrorlist generated by Reflector\n\n" ) );
    // pacman can't fetch rsync:// or file:// mirrors; one such line rejects the whole list.
    CHECK_FALSE( HelperCommands::mirrorlistHasServers( "Server = rsync://example.org/archlinux/$repo/os/$arch\n" ) );
    CHECK_FALSE( HelperCommands::mirrorlistHasServers(
        "Server = https://example.org/$repo/os/$arch\nServer = file:///tmp/$repo\n" ) );
    CHECK( HelperCommands::mirrorlistHasServers(
        "Server = https://a.example/$repo/os/$arch\nServer = http://b.example/$repo/os/$arch\n" ) );
}
