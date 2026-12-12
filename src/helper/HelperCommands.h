#ifndef HELPERCOMMANDS_H
#define HELPERCOMMANDS_H

// Pure argument parsing and validation for archer-helper. No I/O, no root, no Qt: everything
// here is unit-tested. The helper never passes a value it received on to a program unless it
// matched one of the allow-lists below, and it builds every argv itself from constants.

#include <set>
#include <string>
#include <sys/types.h>
#include <vector>

namespace HelperCommands
{

enum class Verb
{
    SystemUpdate,
    UpdateMirrorlist,
    InstallDrivers,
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

// install-drivers: allowlisted package and unit names, deduplicated, in the order given.
struct DriverRequest
{
    std::vector< std::string > install;
    std::vector< std::string > remove;
    std::vector< std::string > enable;
};

struct Request
{
    Verb verb = Verb::SystemUpdate;
    MirrorlistOptions mirrorlist;
    DriverRequest drivers;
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

// What install-drivers needs to know about the system to plan its steps; main.cpp reads it.
struct DriverFacts
{
    std::set< std::string > installedPackages;  // every installed package name
    DatabaseRefresh refresh = DatabaseRefresh::Normal;
    bool grubConfigExists = false;  // /boot/grub/grub.cfg
};

enum class DriverStepKind
{
    Remove,
    Install,
    BootloaderConfig,
    EnableUnits,
};

// One program install-drivers runs, with the line it logs before running it.
struct DriverStep
{
    DriverStepKind kind = DriverStepKind::Remove;
    std::string description;
    std::vector< std::string > argv;  // absolute program path first
};

// Pure: the programs install-drivers runs, in order. Each step runs only if the previous one
// succeeded.
//   1. pacman -Rns of the requested removals that are installed (none: no step). Removing first
//      lets an NVIDIA driver branch switch work: --noconfirm answers pacman's "remove the
//      conflicting package?" question with No, so the old branch must already be gone.
//   2. pacman -Syu (-Syyu when refresh is Forced) --needed of the installs: a full upgrade
//      together with the install, never a refresh alone.
//   3. grub-mkconfig, when GRUB's config exists and a microcode package was removed or newly
//      installed: grub.cfg names /boot/<vendor>-ucode.img, and after a removal it would name a
//      file that no longer exists, which stops the computer from booting.
//   4. systemctl enable of the units.
[[nodiscard]] std::vector< DriverStep > driverSteps( const DriverRequest& request, const DriverFacts& facts );

// True if any microcode package (amd-ucode, intel-ucode) is removed (and installed now) or
// installed (and not installed now) by the request.
[[nodiscard]] bool changesMicrocode( const DriverRequest& request, const DriverFacts& facts );

// "nvidia-open-620.85.02-3" -> "nvidia-open": a directory name in pacman's local database
// without its "-pkgver-pkgrel" suffix. Empty if the name has fewer than two '-'.
[[nodiscard]] std::string packageNameFromLocalDbEntry( const std::string& entry );

// True if a systemd-boot loader entry (the text of /boot/loader/entries/*.conf) loads image
// ("amd-ucode.img") with an initrd line.
[[nodiscard]] bool loaderEntryLoadsImage( const std::string& entryText, const std::string& image );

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
