#include "RefreshDecision.h"

#include <algorithm>
#include <cerrno>
#include <optional>
#include <string_view>
#include <sys/stat.h>
#include <system_error>

namespace HelperCommands
{

namespace
{

namespace fs = std::filesystem;

RefreshDecision
decision( DatabaseRefresh refresh, std::string reason )
{
    RefreshDecision result;
    result.refresh = refresh;
    result.reason = std::move( reason );
    return result;
}

RefreshDecision
readFailure( const fs::path& path, const std::error_code& ec )
{
    RefreshDecision result;
    result.reason = "could not read " + path.string() + ": " + ec.message();
    result.readError = true;
    return result;
}

bool
isDatabase( const fs::path& path )
{
    return path.extension() == ".db";
}

bool
isMirrorlist( const fs::path& path )
{
    constexpr std::string_view suffix = "mirrorlist";
    const std::string name = path.filename().string();
    return name.size() >= suffix.size() && name.compare( name.size() - suffix.size(), suffix.size(), suffix ) == 0;
}

std::chrono::nanoseconds
toNanoseconds( const struct timespec& ts )
{
    return std::chrono::seconds( ts.tv_sec ) + std::chrono::nanoseconds( ts.tv_nsec );
}

enum class StatResult
{
    Ok,
    Skip,  // missing, or not a regular file (a dangling symlink counts as missing)
    Error,
};

// stat()s path, following symlinks. On Ok, file.changed is the later of its mtime and ctime.
StatResult
statFile( const fs::path& path, TimedFile& file, std::error_code& ec )
{
    struct stat st { };
    if ( ::stat( path.c_str(), &st ) != 0 )
    {
        if ( errno == ENOENT )
        {
            return StatResult::Skip;
        }
        ec = std::error_code( errno, std::generic_category() );
        return StatResult::Error;
    }
    if ( !S_ISREG( st.st_mode ) )
    {
        return StatResult::Skip;
    }
    file.path = path.string();
    file.changed = std::max( toNanoseconds( st.st_mtim ), toNanoseconds( st.st_ctim ) );
    return StatResult::Ok;
}

// Appends every regular file in dir whose path matches to files. A missing dir adds nothing.
std::optional< RefreshDecision >
collect( const fs::path& dir, bool ( *matches )( const fs::path& ), std::vector< TimedFile >& files )
{
    std::error_code ec;
    if ( fs::status( dir, ec ).type() == fs::file_type::not_found )
    {
        return std::nullopt;
    }
    std::vector< fs::path > paths;
    for ( fs::directory_iterator it( dir, ec ), end; !ec && it != end; it.increment( ec ) )
    {
        if ( matches( it->path() ) )
        {
            paths.push_back( it->path() );
        }
    }
    if ( ec )
    {
        return readFailure( dir, ec );
    }
    // Directory order is unspecified; sort so the log names files in a stable order.
    std::sort( paths.begin(), paths.end() );

    for ( const auto& path : paths )
    {
        TimedFile file;
        const StatResult result = statFile( path, file, ec );
        if ( result == StatResult::Error )
        {
            return readFailure( path, ec );
        }
        if ( result == StatResult::Ok )
        {
            files.push_back( std::move( file ) );
        }
    }
    return std::nullopt;
}

}  // namespace

RefreshDecision
decideDatabaseRefresh( const std::vector< TimedFile >& configFiles, const std::vector< TimedFile >& databases )
{
    if ( databases.empty() )
    {
        return decision( DatabaseRefresh::Forced, "there are no package databases yet" );
    }
    const auto oldest
        = std::min_element( databases.begin(),
                            databases.end(),
                            []( const TimedFile& a, const TimedFile& b ) { return a.changed < b.changed; } );

    std::string newer;
    for ( const auto& file : configFiles )
    {
        if ( file.changed > oldest->changed )
        {
            newer += ( newer.empty() ? "" : ", " ) + file.path;
        }
    }
    if ( newer.empty() )
    {
        return decision( DatabaseRefresh::Normal,
                         "pacman.conf and the mirrorlists are unchanged since the last database sync" );
    }
    return decision( DatabaseRefresh::Forced,
                     newer + " changed after the last database sync (" + fs::path( oldest->path ).filename().string()
                         + ")" );
}

RefreshDecision
decideDatabaseRefresh( const fs::path& pacmanConf, const fs::path& mirrorlistDir, const fs::path& syncDir )
{
    std::vector< TimedFile > databases;
    if ( auto failure = collect( syncDir, isDatabase, databases ) )
    {
        return *failure;
    }
    if ( databases.empty() )
    {
        return decision( DatabaseRefresh::Forced, "there are no package databases in " + syncDir.string() );
    }

    std::vector< TimedFile > configFiles;
    TimedFile conf;
    std::error_code ec;
    const StatResult confResult = statFile( pacmanConf, conf, ec );
    if ( confResult == StatResult::Error )
    {
        return readFailure( pacmanConf, ec );
    }
    if ( confResult == StatResult::Ok )
    {
        configFiles.push_back( std::move( conf ) );
    }
    if ( auto failure = collect( mirrorlistDir, isMirrorlist, configFiles ) )
    {
        return *failure;
    }

    return decideDatabaseRefresh( configFiles, databases );
}

}  // namespace HelperCommands
