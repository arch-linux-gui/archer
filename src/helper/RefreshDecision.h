#ifndef REFRESHDECISION_H
#define REFRESHDECISION_H

// Whether a system update has to force a database refresh (pacman -Syyu) or a normal one
// (-Syu) is enough. Decided on the root side from file timestamps only: the GUI has no say.
//
// A plain -Sy only downloads a repo database when the mirror's copy is newer than the local
// one. After the mirrorlist or pacman.conf changes, the first new mirror may serve an older
// database than the one pacman has, and the local copy then stays as it is until that mirror
// catches up. -Syy downloads every database regardless; it costs a few MB, so it is only worth
// doing when the configuration changed since the last sync.
//
// "Changed" is the later of a file's mtime and ctime. The mtime alone won't do: pacman sets a
// downloaded database's mtime to the server's Last-Modified time, so a repo that rarely
// publishes (alg-settings) would look older than any recent config change after every sync,
// forcing -Syy every time. Package-installed config files (chaotic-mirrorlist) likewise carry
// the package's mtime. The ctime is when the file last changed on this system.

#include "HelperCommands.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

namespace HelperCommands
{

struct RefreshDecision
{
    DatabaseRefresh refresh = DatabaseRefresh::Normal;
    // Why, for the helper's log: the files that changed, or what could not be read.
    std::string reason;
    // True if a file or directory could not be read, so the decision fell back to Normal.
    bool readError = false;
};

struct TimedFile
{
    std::string path;
    // When the file last changed (see above), since the epoch.
    std::chrono::nanoseconds changed { 0 };
};

// Pure: Forced when there are no databases, or when any config file changed strictly after the
// oldest database. Normal otherwise.
[[nodiscard]] RefreshDecision decideDatabaseRefresh( const std::vector< TimedFile >& configFiles,
                                                     const std::vector< TimedFile >& databases );

// The same, reading the files: the databases are the "*.db" regular files in syncDir (none if
// it doesn't exist); the config files are pacmanConf plus every regular file in mirrorlistDir
// whose name ends in "mirrorlist" (mirrorlist, chaotic-mirrorlist, ...; not mirrorlist.bak or
// mirrorlist.pacnew, which pacman doesn't read). Symlinks are followed. Missing config files,
// and a missing mirrorlistDir, are ignored. If anything can't be read, the result is Normal
// with readError set: an error never forces a refresh.
//
// The helper calls it with /etc/pacman.conf, /etc/pacman.d and /var/lib/pacman/sync.
[[nodiscard]] RefreshDecision decideDatabaseRefresh( const std::filesystem::path& pacmanConf,
                                                     const std::filesystem::path& mirrorlistDir,
                                                     const std::filesystem::path& syncDir );

}  // namespace HelperCommands

#endif  // REFRESHDECISION_H
