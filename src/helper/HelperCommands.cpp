#include "HelperCommands.h"

#include "DriverPackages.h"
#include "HelperProtocol.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <sstream>

namespace HelperCommands
{

namespace
{

bool
isAsciiLetter( char c )
{
    return ( c >= 'A' && c <= 'Z' ) || ( c >= 'a' && c <= 'z' );
}

bool
isAsciiDigit( char c )
{
    return c >= '0' && c <= '9';
}

ParseResult
failure( std::string message )
{
    ParseResult result;
    result.error = std::move( message );
    return result;
}

ParseResult
parseMirrorlistOptions( const std::vector< std::string >& args )
{
    using namespace HelperProtocol;

    ParseResult result;
    result.request.verb = Verb::UpdateMirrorlist;
    auto& options = result.request.mirrorlist;

    bool seenSort = false;
    bool seenLatest = false;
    bool seenTimeout = false;

    // args[ 0 ] is the verb.
    for ( std::size_t i = 1; i < args.size(); i += 2 )
    {
        const std::string& option = args[ i ];
        if ( i + 1 >= args.size() )
        {
            return failure( "missing value for " + option );
        }
        const std::string& value = args[ i + 1 ];

        if ( option == kOptCountry )
        {
            if ( !isValidCountry( value ) )
            {
                return failure( "invalid country" );
            }
            if ( std::find( options.countries.begin(), options.countries.end(), value ) == options.countries.end() )
            {
                options.countries.push_back( value );
            }
        }
        else if ( option == kOptProtocol )
        {
            if ( !isValidProtocol( value ) )
            {
                return failure( "invalid protocol" );
            }
            if ( std::find( options.protocols.begin(), options.protocols.end(), value ) == options.protocols.end() )
            {
                options.protocols.push_back( value );
            }
        }
        else if ( option == kOptSort )
        {
            if ( seenSort || !isValidSort( value ) )
            {
                return failure( "invalid or repeated --sort" );
            }
            seenSort = true;
            options.sort = value;
        }
        else if ( option == kOptLatest )
        {
            if ( seenLatest || !parseBoundedInt( value, kLatestMin, kLatestMax, options.latest ) )
            {
                return failure( "invalid or repeated --latest" );
            }
            seenLatest = true;
        }
        else if ( option == kOptDownloadTimeout )
        {
            if ( seenTimeout
                 || !parseBoundedInt( value, kDownloadTimeoutMin, kDownloadTimeoutMax, options.downloadTimeout ) )
            {
                return failure( "invalid or repeated --download-timeout" );
            }
            seenTimeout = true;
        }
        else
        {
            return failure( "unknown option" );
        }
    }

    if ( options.countries.empty() )
    {
        return failure( "at least one --country is required" );
    }
    if ( options.protocols.empty() )
    {
        options.protocols.push_back( "https" );
    }

    result.ok = true;
    return result;
}

void
appendUnique( std::vector< std::string >& list, const std::string& value )
{
    if ( std::find( list.begin(), list.end(), value ) == list.end() )
    {
        list.push_back( value );
    }
}

bool
contains( const std::vector< std::string >& list, const std::string& value )
{
    return std::find( list.begin(), list.end(), value ) != list.end();
}

bool
isMicrocode( const std::string& package )
{
    return package == "amd-ucode" || package == "intel-ucode";
}

ParseResult
parseDriverOptions( const std::vector< std::string >& args )
{
    using namespace HelperProtocol;

    ParseResult result;
    result.request.verb = Verb::InstallDrivers;
    auto& drivers = result.request.drivers;

    // args[ 0 ] is the verb.
    for ( std::size_t i = 1; i < args.size(); i += 2 )
    {
        const std::string& option = args[ i ];
        if ( option != kOptInstall && option != kOptRemove && option != kOptEnable )
        {
            return failure( "unknown option" );
        }
        if ( i + 1 >= args.size() )
        {
            return failure( "missing value for " + option );
        }
        const std::string& value = args[ i + 1 ];

        if ( option == kOptEnable )
        {
            if ( !DriverPackages::isDriverService( value ) )
            {
                return failure( "--enable: not an allowed unit" );
            }
            appendUnique( drivers.enable, value );
        }
        else
        {
            if ( !DriverPackages::isDriverPackage( value ) )
            {
                return failure( option + ": not an allowed package" );
            }
            appendUnique( option == kOptInstall ? drivers.install : drivers.remove, value );
        }
    }

    if ( drivers.install.empty() && drivers.remove.empty() )
    {
        return failure( "nothing to install or remove" );
    }

    result.ok = true;
    return result;
}

}  // namespace

bool
isValidCountry( const std::string& value )
{
    if ( value.empty() || value.size() > 48 )
    {
        return false;
    }
    if ( !isAsciiLetter( value.front() ) || !isAsciiLetter( value.back() ) )
    {
        return false;
    }
    char previous = 'a';
    for ( const char c : value )
    {
        const bool separator = ( c == ' ' || c == '-' );
        if ( !isAsciiLetter( c ) && !separator )
        {
            return false;
        }
        if ( separator && ( previous == ' ' || previous == '-' ) )
        {
            return false;
        }
        previous = c;
    }
    return true;
}

bool
isValidProtocol( const std::string& value )
{
    // Only what pacman can fetch and the GUI offers. rsync would also make reflector run rsync as
    // root against third-party servers while rating mirrors.
    static constexpr std::array< const char*, 2 > kProtocols = { "https", "http" };
    return std::any_of( kProtocols.begin(), kProtocols.end(), [ & ]( const char* p ) { return value == p; } );
}

bool
isValidSort( const std::string& value )
{
    // reflector --sort choices.
    static constexpr std::array< const char*, 5 > kSorts = { "age", "rate", "country", "score", "delay" };
    return std::any_of( kSorts.begin(), kSorts.end(), [ & ]( const char* s ) { return value == s; } );
}

bool
parseBoundedInt( const std::string& value, int min, int max, int& out )
{
    if ( value.empty() || value.size() > 9 )
    {
        return false;
    }
    if ( !std::all_of( value.begin(), value.end(), isAsciiDigit ) )
    {
        return false;
    }
    if ( value.size() > 1 && value.front() == '0' )
    {
        return false;
    }
    int parsed = 0;
    for ( const char c : value )
    {
        parsed = parsed * 10 + ( c - '0' );
    }
    if ( parsed < min || parsed > max )
    {
        return false;
    }
    out = parsed;
    return true;
}

ParseResult
parseArguments( const std::vector< std::string >& args )
{
    using namespace HelperProtocol;

    if ( args.empty() )
    {
        return failure( "no verb given" );
    }

    const std::string& verb = args.front();
    if ( verb == kVerbSystemUpdate )
    {
        if ( args.size() != 1 )
        {
            return failure( verb + " takes no arguments" );
        }
        ParseResult result;
        result.ok = true;
        result.request.verb = Verb::SystemUpdate;
        return result;
    }
    if ( verb == kVerbUpdateMirrorlist )
    {
        return parseMirrorlistOptions( args );
    }
    if ( verb == kVerbInstallDrivers )
    {
        return parseDriverOptions( args );
    }
    return failure( "unknown verb" );
}

std::vector< std::string >
pacmanArgv( DatabaseRefresh refresh )
{
    if ( refresh == DatabaseRefresh::Forced )
    {
        return { "/usr/bin/pacman", "--noconfirm", "-Syyu" };
    }
    return { "/usr/bin/pacman", "--noconfirm", "-Syu" };
}

bool
changesMicrocode( const DriverRequest& request, const DriverFacts& facts )
{
    const auto installed = [ & ]( const std::string& p ) { return facts.installedPackages.count( p ) > 0; };
    for ( const auto& p : request.remove )
    {
        if ( isMicrocode( p ) && installed( p ) )
        {
            return true;
        }
    }
    for ( const auto& p : request.install )
    {
        // Removed and reinstalled counts as a change too: the removal deleted the image.
        if ( isMicrocode( p ) && ( !installed( p ) || contains( request.remove, p ) ) )
        {
            return true;
        }
    }
    return false;
}

std::vector< DriverStep >
driverSteps( const DriverRequest& request, const DriverFacts& facts )
{
    std::vector< DriverStep > steps;

    std::vector< std::string > removals;
    for ( const auto& p : request.remove )
    {
        if ( facts.installedPackages.count( p ) > 0 )
        {
            removals.push_back( p );
        }
    }
    if ( !removals.empty() )
    {
        DriverStep step;
        step.kind = DriverStepKind::Remove;
        step.description = "Removing";
        step.argv = { "/usr/bin/pacman", "-Rns", "--noconfirm", "--" };
        for ( const auto& p : removals )
        {
            step.description += ' ' + p;
            step.argv.push_back( p );
        }
        steps.push_back( std::move( step ) );
    }

    if ( !request.install.empty() )
    {
        const bool forced = facts.refresh == DatabaseRefresh::Forced;
        DriverStep step;
        step.kind = DriverStepKind::Install;
        step.description = forced ? "Upgrading the system (forced database refresh) and installing"
                                  : "Upgrading the system and installing";
        step.argv = { "/usr/bin/pacman", forced ? "-Syyu" : "-Syu", "--needed", "--noconfirm", "--" };
        for ( const auto& p : request.install )
        {
            step.description += ' ' + p;
            step.argv.push_back( p );
        }
        steps.push_back( std::move( step ) );
    }

    if ( facts.grubConfigExists && changesMicrocode( request, facts ) )
    {
        steps.push_back( { DriverStepKind::BootloaderConfig,
                           "Updating the GRUB configuration for the changed microcode",
                           { "/usr/bin/grub-mkconfig", "-o", "/boot/grub/grub.cfg" } } );
    }

    if ( !request.enable.empty() )
    {
        DriverStep step;
        step.kind = DriverStepKind::EnableUnits;
        step.description = "Enabling";
        step.argv = { "/usr/bin/systemctl", "enable", "--" };
        for ( const auto& unit : request.enable )
        {
            step.description += ' ' + unit;
            step.argv.push_back( unit );
        }
        steps.push_back( std::move( step ) );
    }

    return steps;
}

std::string
packageNameFromLocalDbEntry( const std::string& entry )
{
    const auto rel = entry.rfind( '-' );
    if ( rel == std::string::npos || rel == 0 )
    {
        return { };
    }
    const auto ver = entry.rfind( '-', rel - 1 );
    if ( ver == std::string::npos || ver == 0 )
    {
        return { };
    }
    return entry.substr( 0, ver );
}

bool
loaderEntryLoadsImage( const std::string& entryText, const std::string& image )
{
    std::istringstream stream( entryText );
    std::string line;
    while ( std::getline( stream, line ) )
    {
        std::istringstream words( line );
        std::string key;
        if ( !( words >> key ) || key != "initrd" )
        {
            continue;
        }
        std::string path;
        while ( words >> path )
        {
            const auto slash = path.find_last_of( "/\\" );
            const std::string name = slash == std::string::npos ? path : path.substr( slash + 1 );
            if ( name == image )
            {
                return true;
            }
        }
    }
    return false;
}

std::vector< std::string >
reflectorArgv( const MirrorlistOptions& options, const std::string& savePath )
{
    const auto join = []( const std::vector< std::string >& items )
    {
        std::string joined;
        for ( const auto& item : items )
        {
            if ( !joined.empty() )
            {
                joined += ',';
            }
            joined += item;
        }
        return joined;
    };

    return {
        "/usr/bin/reflector",
        "--country",
        join( options.countries ),
        "--protocol",
        join( options.protocols ),
        "--latest",
        std::to_string( options.latest ),
        "--sort",
        options.sort,
        "--download-timeout",
        std::to_string( options.downloadTimeout ),
        "--save",
        savePath,
        "--verbose",
    };
}

std::string
checkInvocation( uid_t effectiveUid, const char* pkexecUid )
{
    if ( effectiveUid != 0 )
    {
        return "archer-helper must run as root (via pkexec)";
    }
    if ( pkexecUid == nullptr || *pkexecUid == '\0' )
    {
        return "archer-helper must be started by pkexec";
    }
    for ( const char* p = pkexecUid; *p != '\0'; ++p )
    {
        if ( !isAsciiDigit( *p ) )
        {
            return "invalid PKEXEC_UID";
        }
    }
    return { };
}

std::string
sanitizedLang( const char* lang )
{
    static const std::string kDefault = "C.UTF-8";
    if ( lang == nullptr )
    {
        return kDefault;
    }
    const std::string value = lang;
    if ( value.empty() || value.size() > 64 || !isAsciiLetter( value.front() ) )
    {
        return kDefault;
    }
    // language[_territory][.codeset][@modifier], letters/digits plus those separators and '-'.
    int dots = 0;
    int ats = 0;
    for ( const char c : value )
    {
        if ( c == '.' )
        {
            ++dots;
        }
        else if ( c == '@' )
        {
            ++ats;
        }
        else if ( !isAsciiLetter( c ) && !isAsciiDigit( c ) && c != '_' && c != '-' )
        {
            return kDefault;
        }
    }
    if ( dots > 1 || ats > 1 )
    {
        return kDefault;
    }
    return value;
}

std::vector< std::string >
cleanEnvironment( const char* lang )
{
    return {
        "PATH=/usr/bin",
        "HOME=/root",
        "LANG=" + sanitizedLang( lang ),
    };
}

bool
mirrorlistHasServers( const std::string& text )
{
    // At least one Server line, and every Server line must be an http(s) URL pacman can fetch.
    bool found = false;
    std::istringstream stream( text );
    std::string line;
    while ( std::getline( stream, line ) )
    {
        const auto start = line.find_first_not_of( " \t" );
        if ( start == std::string::npos || line.compare( start, 6, "Server" ) != 0 )
        {
            continue;
        }
        const auto equals = line.find_first_not_of( " \t", start + 6 );
        if ( equals == std::string::npos || line[ equals ] != '=' )
        {
            continue;
        }
        const auto url = line.find_first_not_of( " \t", equals + 1 );
        if ( url == std::string::npos
             || ( line.compare( url, 8, "https://" ) != 0 && line.compare( url, 7, "http://" ) != 0 ) )
        {
            return false;
        }
        found = true;
    }
    return found;
}

}  // namespace HelperCommands
