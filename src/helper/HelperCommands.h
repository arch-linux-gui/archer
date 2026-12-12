#ifndef HELPERCOMMANDS_H
#define HELPERCOMMANDS_H

// Pure argument parsing and validation for archer-helper. No I/O, no root, no Qt: everything
// here is unit-tested. The helper never passes a value it received on to a program unless it
// matched one of the allow-lists below, and it builds every argv itself from constants.

#include <string>
#include <sys/types.h>
#include <vector>

namespace HelperCommands
{

enum class Verb
{
    SystemUpdate,
    RefreshUpdate,
    UpdateMirrorlist,
};

// How system-update refreshes the package databases: -Syu, or -Syyu, which downloads every
// database even if the mirror's copy is not newer. Chosen by decideDatabaseRefresh()
// (RefreshDecision.h), never by the caller.
enum class DatabaseRefresh
{
    Normal,
    Forced,
};

struct MirrorlistOptions
{
    std::vector< std::string > countries;
    std::vector< std::string > protocols;
    std::string sort = "rate";
    int latest = 5;
    int downloadTimeout = 10;
};

struct Request
{
    Verb verb = Verb::SystemUpdate;
    MirrorlistOptions mirrorlist;
};

struct ParseResult
{
    bool ok = false;
    Request request;
    std::string error;
};

// Parses the helper's arguments (argv[1..], i.e. without the program name). Rejects unknown
// verbs and options, extra arguments, missing or repeated values and anything failing the
// validators below.
[[nodiscard]] ParseResult parseArguments( const std::vector< std::string >& args );

// A country name or two-letter code as reflector knows them ("Germany", "United States", "DE"):
// ASCII letters and single inner spaces or hyphens, starting and ending with a letter, at most
// 48 characters. That rules out commas (reflector's list separator), option-like values and
// every shell or control character.
[[nodiscard]] bool isValidCountry( const std::string& value );
[[nodiscard]] bool isValidProtocol( const std::string& value );
[[nodiscard]] bool isValidSort( const std::string& value );

// Parses a decimal integer (digits only, no sign, no leading zero, no whitespace) in
// [min, max]. Returns false for anything else.
[[nodiscard]] bool parseBoundedInt( const std::string& value, int min, int max, int& out );

// argv (absolute program path first) for a full system upgrade: pacman -Syu, or -Syyu when
// refresh is Forced. Never a refresh without the upgrade.
[[nodiscard]] std::vector< std::string > pacmanArgv( DatabaseRefresh refresh );

// argv (absolute program path first) for reflector, writing to savePath.
[[nodiscard]] std::vector< std::string > reflectorArgv( const MirrorlistOptions& options, const std::string& savePath );

// Checks that the helper runs as root and was started by pkexec. pkexecUid is the value of the
// PKEXEC_UID environment variable (nullptr if unset). Returns an empty string when allowed,
// otherwise the reason.
[[nodiscard]] std::string checkInvocation( uid_t effectiveUid, const char* pkexecUid );

// The LANG to pass on: the caller's value if it looks like a locale name ("de_DE.UTF-8",
// "C.UTF-8", "sr_RS@latin"), otherwise "C.UTF-8".
[[nodiscard]] std::string sanitizedLang( const char* lang );

// The complete environment for the programs the helper runs.
[[nodiscard]] std::vector< std::string > cleanEnvironment( const char* lang );

// True if text (a mirrorlist written by reflector) has at least one "Server = " line.
[[nodiscard]] bool mirrorlistHasServers( const std::string& text );

}  // namespace HelperCommands

#endif  // HELPERCOMMANDS_H
