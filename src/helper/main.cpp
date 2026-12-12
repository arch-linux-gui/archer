// archer-helper: the only program archer runs as root. pkexec starts it (polkit action
// org.arkalinuxgui.archer.run-helper, see data/org.arkalinuxgui.archer.policy.in); it accepts a
// fixed verb plus validated options (HelperCommands.h) and runs pacman or reflector by absolute
// path, with a minimal environment and argv it built itself.

#include "HelperCommands.h"
#include "HelperProtocol.h"
#include "RefreshDecision.h"

#include <cerrno>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <fstream>
#include <iterator>
#include <string>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

namespace
{

constexpr const char* kPacmanLock = "/var/lib/pacman/db.lck";
constexpr const char* kPacmanConf = "/etc/pacman.conf";
constexpr const char* kPacmanSyncDir = "/var/lib/pacman/sync";
constexpr const char* kMirrorlistDir = "/etc/pacman.d";
constexpr const char* kMirrorlist = "/etc/pacman.d/mirrorlist";
constexpr const char* kMirrorlistBackup = "/etc/pacman.d/mirrorlist.bak";

void
printError( const std::string& message )
{
    std::fprintf( stderr, "archer-helper: %s\n", message.c_str() );
    std::fflush( stderr );
}

// Owns a vector of strings plus the char* array execve wants.
class CStringArray
{
public:
    explicit CStringArray( std::vector< std::string > strings )
        : storage( std::move( strings ) )
    {
        pointers.reserve( storage.size() + 1 );
        for ( auto& s : storage )
        {
            pointers.push_back( s.data() );
        }
        pointers.push_back( nullptr );
    }
    CStringArray( const CStringArray& ) = delete;
    CStringArray& operator=( const CStringArray& ) = delete;
    CStringArray( CStringArray&& ) = delete;
    CStringArray& operator=( CStringArray&& ) = delete;
    ~CStringArray() = default;

    char* const* data() { return pointers.data(); }

private:
    std::vector< std::string > storage;
    std::vector< char* > pointers;
};

// Closes a file descriptor on scope exit.
class FileDescriptor
{
public:
    explicit FileDescriptor( int fd )
        : fd( fd )
    {
    }
    FileDescriptor( const FileDescriptor& ) = delete;
    FileDescriptor& operator=( const FileDescriptor& ) = delete;
    FileDescriptor( FileDescriptor&& ) = delete;
    FileDescriptor& operator=( FileDescriptor&& ) = delete;
    ~FileDescriptor()
    {
        if ( fd >= 0 )
        {
            ::close( fd );
        }
    }

    [[nodiscard]] int get() const { return fd; }

private:
    int fd;
};

// Removes a path on scope exit unless released.
class UnlinkGuard
{
public:
    explicit UnlinkGuard( std::string path )
        : path( std::move( path ) )
    {
    }
    UnlinkGuard( const UnlinkGuard& ) = delete;
    UnlinkGuard& operator=( const UnlinkGuard& ) = delete;
    UnlinkGuard( UnlinkGuard&& ) = delete;
    UnlinkGuard& operator=( UnlinkGuard&& ) = delete;
    ~UnlinkGuard()
    {
        if ( !path.empty() )
        {
            ::unlink( path.c_str() );
        }
    }

    void release() { path.clear(); }

private:
    std::string path;
};

[[noreturn]] void
execOrDie( const std::vector< std::string >& argv, const std::vector< std::string >& env )
{
    // execve discards stdio buffers, and stdout is a pipe to archer (fully buffered).
    std::fflush( stdout );
    std::fflush( stderr );
    CStringArray cArgv( argv );
    CStringArray cEnv( env );
    ::execve( argv.front().c_str(), cArgv.data(), cEnv.data() );
    printError( "could not run " + argv.front() + ": " + std::strerror( errno ) );
    std::_Exit( HelperProtocol::kExitOsError );
}

// Runs argv as a child and returns its exit code (128 + signal if it was killed).
int
runChild( const std::vector< std::string >& argv, const std::vector< std::string >& env )
{
    std::fflush( stdout );
    std::fflush( stderr );

    const pid_t pid = ::fork();
    if ( pid < 0 )
    {
        printError( std::string( "fork failed: " ) + std::strerror( errno ) );
        return HelperProtocol::kExitOsError;
    }
    if ( pid == 0 )
    {
        execOrDie( argv, env );
    }

    int status = 0;
    while ( ::waitpid( pid, &status, 0 ) < 0 )
    {
        if ( errno != EINTR )
        {
            printError( std::string( "waitpid failed: " ) + std::strerror( errno ) );
            return HelperProtocol::kExitOsError;
        }
    }
    if ( WIFEXITED( status ) )
    {
        return WEXITSTATUS( status );
    }
    if ( WIFSIGNALED( status ) )
    {
        return 128 + WTERMSIG( status );
    }
    return HelperProtocol::kExitOsError;
}

[[nodiscard]] bool
readFile( const std::string& path, std::string& out )
{
    std::ifstream in( path, std::ios::binary );
    if ( !in )
    {
        return false;
    }
    out.assign( std::istreambuf_iterator< char >( in ), std::istreambuf_iterator< char >() );
    return !in.bad();
}

// Writes content to a new temporary file in kMirrorlistDir and renames it over target, so
// target is always either the old or the new file, never a partial one.
[[nodiscard]] bool
replaceAtomically( const std::string& target, const std::string& content )
{
    std::string tmpl = std::string( kMirrorlistDir ) + "/.archer-tmp-XXXXXX";
    FileDescriptor fd( ::mkostemp( tmpl.data(), O_CLOEXEC ) );
    if ( fd.get() < 0 )
    {
        return false;
    }
    UnlinkGuard guard( tmpl );

    std::size_t written = 0;
    while ( written < content.size() )
    {
        const ssize_t n = ::write( fd.get(), content.data() + written, content.size() - written );
        if ( n < 0 )
        {
            if ( errno == EINTR )
            {
                continue;
            }
            return false;
        }
        written += static_cast< std::size_t >( n );
    }
    if ( ::fchmod( fd.get(), 0644 ) != 0 || ::fsync( fd.get() ) != 0 )
    {
        return false;
    }
    if ( ::rename( tmpl.c_str(), target.c_str() ) != 0 )
    {
        return false;
    }
    guard.release();
    return true;
}

void
syncDirectory( const char* path )
{
    FileDescriptor dir( ::open( path, O_RDONLY | O_DIRECTORY | O_CLOEXEC ) );
    if ( dir.get() >= 0 )
    {
        ::fsync( dir.get() );
    }
}

// Forced if pacman.conf or a mirrorlist changed since the last sync (see RefreshDecision.h).
// Logs the choice and its reason; a read error is logged and means a normal refresh.
HelperCommands::DatabaseRefresh
chooseDatabaseRefresh()
{
    const auto decision = HelperCommands::decideDatabaseRefresh( kPacmanConf, kMirrorlistDir, kPacmanSyncDir );
    if ( decision.readError )
    {
        printError( decision.reason + "; not forcing a database refresh" );
    }
    if ( decision.refresh == HelperCommands::DatabaseRefresh::Forced )
    {
        std::printf( "Forcing a full database refresh (pacman -Syyu): %s\n", decision.reason.c_str() );
    }
    else
    {
        std::printf( "Refreshing the databases normally (pacman -Syu)%s%s\n",
                     decision.readError ? "" : ": ",
                     decision.readError ? "" : decision.reason.c_str() );
    }
    return decision.refresh;
}

// verb is SystemUpdate (the helper chooses the refresh) or RefreshUpdate (always forced).
int
runPacman( HelperCommands::Verb verb, const std::vector< std::string >& env )
{
    struct stat st { };
    if ( ::lstat( kPacmanLock, &st ) == 0 )
    {
        printError( std::string( "pacman is already running (" ) + kPacmanLock
                    + " exists). Wait for it to finish; if no pacman is running, remove the lock "
                      "file yourself." );
        return HelperProtocol::kExitPacmanLocked;
    }

    const auto refresh = ( verb == HelperCommands::Verb::RefreshUpdate ) ? HelperCommands::DatabaseRefresh::Forced
                                                                         : chooseDatabaseRefresh();

    // Keep pacman alive if archer goes away: with SIGPIPE ignored (inherited across exec), a
    // closed output pipe makes its writes fail instead of killing it mid-transaction.
    std::signal( SIGPIPE, SIG_IGN );
    execOrDie( HelperCommands::pacmanArgv( refresh ), env );
}

// reflector's own --save truncates and rewrites the target in place, so a failed, interrupted or
// empty run would leave pacman without mirrors. Instead it writes to a fresh root-owned file
// in /etc/pacman.d; only a complete list with at least one Server line replaces the mirrorlist
// (by rename, atomic), after the previous one is copied to mirrorlist.bak.
int
runMirrorlistUpdate( const HelperCommands::MirrorlistOptions& options, const std::vector< std::string >& env )
{
    std::string tmpl = std::string( kMirrorlistDir ) + "/.archer-reflector-XXXXXX";
    FileDescriptor fd( ::mkostemp( tmpl.data(), O_CLOEXEC ) );
    if ( fd.get() < 0 )
    {
        printError( std::string( "could not create a temporary file in " ) + kMirrorlistDir + ": "
                    + std::strerror( errno ) );
        return HelperProtocol::kExitCantCreate;
    }
    UnlinkGuard guard( tmpl );

    std::signal( SIGPIPE, SIG_IGN );
    const int code = runChild( HelperCommands::reflectorArgv( options, tmpl ), env );
    if ( code != 0 )
    {
        printError( "reflector failed (exit code " + std::to_string( code ) + "); the mirrorlist was not changed" );
        return code;
    }

    std::string generated;
    if ( !readFile( tmpl, generated ) )
    {
        printError( "could not read reflector's output; the mirrorlist was not changed" );
        return HelperProtocol::kExitCantCreate;
    }
    if ( !HelperCommands::mirrorlistHasServers( generated ) )
    {
        printError( "reflector found no matching mirrors; the mirrorlist was not changed" );
        return HelperProtocol::kExitNoMirrors;
    }

    std::string previous;
    if ( readFile( kMirrorlist, previous ) && !replaceAtomically( kMirrorlistBackup, previous ) )
    {
        printError( std::string( "could not back up the mirrorlist: " ) + std::strerror( errno ) );
        return HelperProtocol::kExitCantCreate;
    }

    if ( ::fchmod( fd.get(), 0644 ) != 0 || ::fsync( fd.get() ) != 0 || ::rename( tmpl.c_str(), kMirrorlist ) != 0 )
    {
        printError( std::string( "could not install the new mirrorlist: " ) + std::strerror( errno ) );
        return HelperProtocol::kExitCantCreate;
    }
    guard.release();
    syncDirectory( kMirrorlistDir );

    std::printf( "Mirrorlist updated; the previous one was saved as %s\n", kMirrorlistBackup );
    return 0;
}

}  // namespace

int
main( int argc, char* argv[] )
{
    ::umask( 022 );

    const std::string denied = HelperCommands::checkInvocation( ::geteuid(), std::getenv( "PKEXEC_UID" ) );
    if ( !denied.empty() )
    {
        printError( denied );
        return HelperProtocol::kExitNotPermitted;
    }

    std::vector< std::string > args;
    for ( int i = 1; i < argc; ++i )
    {
        args.emplace_back( argv[ i ] );
    }

    const auto parsed = HelperCommands::parseArguments( args );
    if ( !parsed.ok )
    {
        printError( "rejected request: " + parsed.error );
        return HelperProtocol::kExitUsage;
    }

    const auto env = HelperCommands::cleanEnvironment( std::getenv( "LANG" ) );

    switch ( parsed.request.verb )
    {
    case HelperCommands::Verb::SystemUpdate:
    case HelperCommands::Verb::RefreshUpdate:
        return runPacman( parsed.request.verb, env );
    case HelperCommands::Verb::UpdateMirrorlist:
        return runMirrorlistUpdate( parsed.request.mirrorlist, env );
    }
    return HelperProtocol::kExitUsage;
}
