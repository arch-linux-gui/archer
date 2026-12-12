#include "HelperCommands.h"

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
    if ( verb == kVerbSystemUpdate || verb == kVerbRefreshUpdate )
    {
        if ( args.size() != 1 )
        {
            return failure( verb + " takes no arguments" );
        }
        ParseResult result;
        result.ok = true;
        result.request.verb = ( verb == kVerbSystemUpdate ) ? Verb::SystemUpdate : Verb::RefreshUpdate;
        return result;
    }
    if ( verb == kVerbUpdateMirrorlist )
    {
        return parseMirrorlistOptions( args );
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
