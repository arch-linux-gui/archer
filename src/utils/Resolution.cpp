#include "Resolution.h"

#include <spdlog/spdlog.h>

#include <QProcess>
#include <QProcessEnvironment>

namespace Resolution
{

Command
commandFor( const QString& desktopEnv )
{
    if ( desktopEnv == "xfce" )
    {
        return { "xfce4-display-settings", { } };
    }
    if ( desktopEnv == "gnome" )
    {
        return { "gnome-control-center", { "display" } };
    }
    if ( desktopEnv == "kde" )
    {
        return { "kcmshell6", { "kcm_kscreen" } };
    }
    return { };
}

void
screenResolution( const QString& desktopEnv )
{
    const auto command = commandFor( desktopEnv );
    if ( command.program.isEmpty() )
    {
        spdlog::warn( "Unsupported desktop environment: {}", desktopEnv.toStdString() );
        return;
    }

    QProcess process;
    process.setProgram( command.program );
    process.setArguments( command.arguments );
    if ( desktopEnv == "kde" )
    {
        // Remove problematic environment variables for KDE. The non-static startDetached()
        // below is what makes this environment apply; the static overload ignores it.
        auto env = QProcessEnvironment::systemEnvironment();
        env.remove( "LD_LIBRARY_PATH" );
        process.setProcessEnvironment( env );
    }
    if ( !process.startDetached() )
    {
        spdlog::error( "Could not start {}", command.program.toStdString() );
    }
}

}  // namespace Resolution
