#include "dialogs/MirrorListParsing.h"

#include <catch2/catch_test_macros.hpp>

#include "HelperCommands.h"

#include <string>
#include <vector>

TEST_CASE( "MirrorListParsing parses a matched server line", "[mirrorlist][parsing]" )
{
    const auto parsed = MirrorListParsing::parseLine(
        "[2024-01-15 10:30:45] INFO: https://mirror.example.com/archlinux 5.2 MiB/s 0.5 s" );

    CHECK( parsed.server == "https://mirror.example.com/archlinux" );
    CHECK( parsed.rate == "5.2 MiB/s" );
    CHECK( parsed.time == "0.5 s" );
    CHECK( parsed.logType.isEmpty() );
}

TEST_CASE( "MirrorListParsing parses an INFO line without a server pattern", "[mirrorlist][parsing]" )
{
    const auto parsed = MirrorListParsing::parseLine( "[2024-01-15 10:30:45] INFO: Retrieving mirrorlist" );

    CHECK( parsed.server == "Retrieving mirrorlist" );
    CHECK( parsed.rate.isEmpty() );
    CHECK( parsed.time.isEmpty() );
    CHECK( parsed.logType.isEmpty() );
}

TEST_CASE( "MirrorListParsing parses a WARNING line", "[mirrorlist][parsing]" )
{
    const auto parsed = MirrorListParsing::parseLine( "[2024-01-15 10:30:45] WARNING: Could not connect to mirror" );

    CHECK( parsed.server == "Could not connect to mirror" );
    CHECK( parsed.rate == "WARNING" );
    CHECK( parsed.time == "N/A" );
    CHECK( parsed.logType == "WARNING" );
}

TEST_CASE( "MirrorListParsing parses an ERROR line", "[mirrorlist][parsing]" )
{
    const auto parsed = MirrorListParsing::parseLine( "[2024-01-15 10:30:45] ERROR: reflector failed" );

    CHECK( parsed.server == "reflector failed" );
    CHECK( parsed.rate == "ERROR" );
    CHECK( parsed.time == "N/A" );
    CHECK( parsed.logType == "ERROR" );
}

TEST_CASE( "MirrorListParsing passes an unmatched line through raw", "[mirrorlist][parsing]" )
{
    const auto parsed = MirrorListParsing::parseLine( "some unstructured reflector output" );

    CHECK( parsed.server == "some unstructured reflector output" );
    CHECK( parsed.rate.isEmpty() );
    CHECK( parsed.time.isEmpty() );
    CHECK( parsed.logType.isEmpty() );
}

TEST_CASE( "MirrorListParsing handles an empty line", "[mirrorlist][parsing]" )
{
    const auto parsed = MirrorListParsing::parseLine( "" );

    CHECK( parsed.server.isEmpty() );
    CHECK( parsed.logType.isEmpty() );
}

TEST_CASE( "MirrorListParsing::helperArguments produces a request archer-helper accepts", "[mirrorlist][helper]" )
{
    MirrorListParsing::Request request;
    request.countries = { "Germany", "United States" };
    request.protocols = { "https", "http" };
    request.sort = "delay";
    request.latest = 7;
    request.downloadTimeout = 30;

    const QStringList args = MirrorListParsing::helperArguments( request );
    CHECK( args
           == QStringList { "update-mirrorlist",
                            "--country",
                            "Germany",
                            "--country",
                            "United States",
                            "--protocol",
                            "https",
                            "--protocol",
                            "http",
                            "--sort",
                            "delay",
                            "--latest",
                            "7",
                            "--download-timeout",
                            "30" } );

    std::vector< std::string > stdArgs;
    for ( const auto& a : args )
    {
        stdArgs.push_back( a.toStdString() );
    }
    const auto parsed = HelperCommands::parseArguments( stdArgs );
    REQUIRE( parsed.ok );
    CHECK( parsed.request.mirrorlist.countries == std::vector< std::string > { "Germany", "United States" } );
    CHECK( parsed.request.mirrorlist.latest == 7 );
}

TEST_CASE( "MirrorListParsing::helperArguments defaults to https", "[mirrorlist][helper]" )
{
    MirrorListParsing::Request request;
    request.countries = { "Worldwide" };
    const QStringList args = MirrorListParsing::helperArguments( request );
    CHECK( args.contains( "https" ) );
    CHECK_FALSE( args.contains( "http" ) );
}

TEST_CASE( "Every country the Update MirrorList page offers passes archer-helper's check", "[mirrorlist][helper]" )
{
    // Keep in step with MirrorlistPage::setupCountriesSection().
    for ( const char* country : { "Australia",
                                  "Brazil",
                                  "Canada",
                                  "China",
                                  "France",
                                  "Germany",
                                  "India",
                                  "Japan",
                                  "Netherlands",
                                  "Russia",
                                  "Sweden",
                                  "United Kingdom",
                                  "United States",
                                  "Worldwide" } )
    {
        INFO( country );
        CHECK( HelperCommands::isValidCountry( country ) );
    }
}
