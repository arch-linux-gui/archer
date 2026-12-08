#include "Extras.h"

#include <spdlog/spdlog.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QUrl>

#include <chrono>

namespace
{

constexpr const char* kCalamaresLauncher = "/etc/calamares/launch.sh";

// launch.sh asks for authentication before Calamares appears in /proc; for this long after a
// launch the installer counts as running, so a second click doesn't start it twice.
constexpr std::chrono::seconds kLaunchGracePeriod { 15 };

std::atomic< bool > calamaresRunningForTest { false };
std::atomic< std::chrono::steady_clock::rep > lastLaunch { 0 };
std::atomic< bool > launched { false };

bool
withinLaunchGracePeriod()
{
    if ( !launched.load() )
    {
        return false;
    }
    const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto elapsed = std::chrono::steady_clock::duration( now - lastLaunch.load() );
    return elapsed < kLaunchGracePeriod;
}

}  // namespace

namespace Extras
{

QString
getDesktopEnvironment()
{
    auto env = QProcessEnvironment::systemEnvironment();
    return env.value( "XDG_CURRENT_DESKTOP", "" ).toLower();
}

bool
isWebUrl( const QString& url )
{
    const QUrl parsed( url, QUrl::StrictMode );
    if ( !parsed.isValid() || parsed.host().isEmpty() )
    {
        return false;
    }
    const QString scheme = parsed.scheme().toLower();
    return scheme == "https" || scheme == "http";
}

bool
openUrl( const QString& url )
{
    if ( !isWebUrl( url ) )
    {
        spdlog::warn( "Refusing to open non-web URL: {}", url.toStdString() );
        return false;
    }
    return QProcess::startDetached( "xdg-open", { url } );
}

bool
checkIfLiveISO()
{
    return QFile::exists( "/run/archiso" );
}

bool
isProcessRunning( const QString& processName )
{
    QDir procDir( "/proc" );
    const auto entries = procDir.entryList( QDir::Dirs | QDir::NoDotAndDotDot );

    for ( const QString& entry : entries )
    {
        bool isPid = false;
        entry.toLongLong( &isPid );
        if ( !isPid )
        {
            continue;
        }

        QFile commFile( "/proc/" + entry + "/comm" );
        if ( !commFile.open( QIODevice::ReadOnly | QIODevice::Text ) )
        {
            // Process likely exited between listing /proc and reading its comm file; skip it.
            continue;
        }

        if ( QString::fromUtf8( commFile.readAll() ).trimmed() == processName )
        {
            return true;
        }
    }

    return false;
}

bool
isCalamaresRunning()
{
    // The real OS probe ("launch.sh" is the script's comm while it runs, "calamares" the
    // installer's), plus the grace period after this app's own launch and the test hook.
    return calamaresRunningForTest.load() || withinLaunchGracePeriod() || isProcessRunning( "calamares" )
        || isProcessRunning( "launch.sh" );
}

#ifdef ENABLE_TEST_HOOKS
void
setCalamaresRunningForTest( bool running )
{
    calamaresRunningForTest = running;
}
#endif

bool
runCalamaresIfLiveISO( bool isLiveISO )
{
    if ( !isLiveISO )
    {
        return false;
    }
    if ( isCalamaresRunning() )
    {
        spdlog::debug( "Calamares is already running" );
        return false;
    }

    // alg-theme-cala-config installs launch.sh with mode 755 and a #!/usr/bin/bash line; should
    // the mode ever be lost, run the same constant path through bash instead of failing.
    const QString launcher = QString::fromLatin1( kCalamaresLauncher );
    const bool executable = QFileInfo( launcher ).isExecutable();
    const QString program = executable ? launcher : QStringLiteral( "/usr/bin/bash" );
    const QStringList args = executable ? QStringList() : QStringList { launcher };

    if ( !QProcess::startDetached( program, args ) )
    {
        spdlog::error( "Could not start {}", kCalamaresLauncher );
        return false;
    }
    lastLaunch = std::chrono::steady_clock::now().time_since_epoch().count();
    launched = true;
    return true;
}

}  // namespace Extras
