#ifndef HELPERPROTOCOL_H
#define HELPERPROTOCOL_H

// The contract between archer (unprivileged GUI) and archer-helper (runs as root via pkexec).
// Plain C++ with no Qt, so both sides include it. The helper's own exit codes are taken from
// <sysexits.h>'s range (64-78), which neither pacman (0/1) nor reflector (0/1) nor pkexec
// (126/127) use, so the GUI can tell them apart.

namespace HelperProtocol
{

// Verbs: the helper's first and only positional argument.
inline constexpr const char* kVerbSystemUpdate = "system-update";
inline constexpr const char* kVerbUpdateMirrorlist = "update-mirrorlist";
inline constexpr const char* kVerbInstallDrivers = "install-drivers";

// Options of update-mirrorlist. Each takes exactly one value, as the next argument (no
// --opt=value form). --country and --protocol may repeat; the others may appear once.
inline constexpr const char* kOptCountry = "--country";
inline constexpr const char* kOptProtocol = "--protocol";
inline constexpr const char* kOptSort = "--sort";
inline constexpr const char* kOptLatest = "--latest";
inline constexpr const char* kOptDownloadTimeout = "--download-timeout";

// Options of install-drivers. Each takes exactly one value, as the next argument, and may
// repeat; every value must be in DriverPackages.h's allowlists. At least one --install or
// --remove is required. A package may be both removed and installed (it is then reinstalled
// after the removal, e.g. nvidia-prime around an NVIDIA driver branch switch).
inline constexpr const char* kOptInstall = "--install";
inline constexpr const char* kOptRemove = "--remove";
inline constexpr const char* kOptEnable = "--enable";

// Ranges accepted for the numeric options; MirrorlistPage's spin boxes use the same bounds.
inline constexpr int kLatestMin = 1;
inline constexpr int kLatestMax = 20;
inline constexpr int kDownloadTimeoutMin = 5;
inline constexpr int kDownloadTimeoutMax = 60;

// Exit codes of the helper itself.
inline constexpr int kExitUsage = 64;  // EX_USAGE: unknown verb, bad or extra argument
inline constexpr int kExitOsError = 71;  // EX_OSERR: fork/exec/wait failed
inline constexpr int kExitCantCreate = 73;  // EX_CANTCREAT: the new mirrorlist could not be written
inline constexpr int kExitPacmanLocked = 75;  // EX_TEMPFAIL: /var/lib/pacman/db.lck exists
inline constexpr int kExitNoMirrors = 76;  // reflector succeeded but produced no Server lines
inline constexpr int kExitNotPermitted = 77;  // EX_NOPERM: not root, or not started by pkexec

// pkexec's own exit codes (see pkexec(1)).
inline constexpr int kPkexecDismissed = 126;  // the user dismissed the authentication dialog
inline constexpr int kPkexecNotAuthorized = 127;  // not authorized, authentication failed, or pkexec error

}  // namespace HelperProtocol

#endif  // HELPERPROTOCOL_H
