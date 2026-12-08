#ifndef EXTRAS_H
#define EXTRAS_H

#include <QString>
#include <atomic>

namespace Extras
{
QString getDesktopEnvironment();
void openUrl( const QString& url );
bool checkIfLiveISO();

// Scans /proc for a running process whose comm (as reported by /proc/<pid>/comm) matches
// processName exactly. Used to probe real OS state rather than trusting in-process bookkeeping.
bool isProcessRunning( const QString& processName );

bool isCalamaresRunning();

// Starts /etc/calamares/launch.sh detached (no shell string, no thread). Returns false if not on
// the live ISO, if Calamares is already running, or if the start failed.
bool runCalamaresIfLiveISO( bool isLiveISO );
#ifdef ENABLE_TEST_HOOKS
// Test-only helper to simulate Calamares state (available only when ENABLE_TEST_HOOKS is defined)
void setCalamaresRunningForTest( bool running );
#endif
}  // namespace Extras

#endif  // EXTRAS_H
