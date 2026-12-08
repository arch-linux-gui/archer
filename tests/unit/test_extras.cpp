#include "utils/Extras.h"

#include <catch2/catch_test_macros.hpp>

#include <QFile>

#include <csignal>
#include <string>
#include <sys/prctl.h>
#include <sys/wait.h>
#include <unistd.h>

TEST_CASE( "isCalamaresRunning reflects the in-process test hook", "[extras][calamares]" )
{
    Extras::setCalamaresRunningForTest( false );
    CHECK_FALSE( Extras::isCalamaresRunning() );

    Extras::setCalamaresRunningForTest( true );
    CHECK( Extras::isCalamaresRunning() );

    Extras::setCalamaresRunningForTest( false );
    CHECK_FALSE( Extras::isCalamaresRunning() );
}

TEST_CASE( "runCalamaresIfLiveISO does nothing off the live ISO", "[extras][calamares]" )
{
    CHECK_FALSE( Extras::runCalamaresIfLiveISO( false ) );
}

TEST_CASE( "isProcessRunning detects and stops detecting a real OS process", "[extras][process]" )
{
    // A comm name unique to this test run, so another process on a busy host or CI runner (a
    // stray `sleep`, say) can't make it pass or fail.
    const std::string name = "archtst" + std::to_string( getpid() % 100000 );
    REQUIRE( name.size() <= 15 );

    const pid_t pid = fork();
    REQUIRE( pid >= 0 );

    if ( pid == 0 )
    {
        prctl( PR_SET_NAME, name.c_str(), 0, 0, 0 );
        for ( ;; )
        {
            pause();
        }
    }

    const QString qname = QString::fromStdString( name );
    bool found = false;
    for ( int i = 0; i < 100 && !found; ++i )
    {
        found = Extras::isProcessRunning( qname );
        if ( !found )
        {
            usleep( 20000 );
        }
    }
    CHECK( found );

    REQUIRE( kill( pid, SIGKILL ) == 0 );
    int status = 0;
    REQUIRE( waitpid( pid, &status, 0 ) == pid );

    // Reaped, so /proc/<pid> is gone and nothing else carries this name.
    CHECK_FALSE( QFile::exists( QString( "/proc/%1" ).arg( pid ) ) );
    CHECK_FALSE( Extras::isProcessRunning( qname ) );
}

TEST_CASE( "isProcessRunning returns false for a process name that doesn't exist", "[extras][process]" )
{
    CHECK_FALSE( Extras::isProcessRunning( "this-process-name-should-never-exist-xyz123" ) );
}

TEST_CASE( "isWebUrl accepts only http and https URLs with a host", "[extras][url]" )
{
    CHECK( Extras::isWebUrl( "https://www.arkalinuxgui.org" ) );
    CHECK( Extras::isWebUrl( "http://example.org/path?q=1" ) );
    CHECK( Extras::isWebUrl( "HTTPS://github.com/arch-linux-gui" ) );

    CHECK_FALSE( Extras::isWebUrl( "file:///etc/passwd" ) );
    CHECK_FALSE( Extras::isWebUrl( "javascript:alert(1)" ) );
    CHECK_FALSE( Extras::isWebUrl( "smb://host/share" ) );
    CHECK_FALSE( Extras::isWebUrl( "--help" ) );
    CHECK_FALSE( Extras::isWebUrl( "/usr/bin/bash" ) );
    CHECK_FALSE( Extras::isWebUrl( "https://" ) );
    CHECK_FALSE( Extras::isWebUrl( "" ) );
}

TEST_CASE( "openUrl refuses non-web URLs without starting anything", "[extras][url]" )
{
    CHECK_FALSE( Extras::openUrl( "file:///etc/passwd" ) );
    CHECK_FALSE( Extras::openUrl( "--version" ) );
}
