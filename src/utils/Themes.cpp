#include "Themes.h"
#include "themes/gnome.h"
#include "themes/kde.h"
#include "themes/xfce.h"

#include <spdlog/spdlog.h>

#include <QProcess>

namespace Themes
{

bool
isDarkTheme( const QString& theme )
{
    const auto themeLower = theme.toLower();
    const QStringList darkKeywords = { "dark", "breezedark", "qogirdark", "prefer-dark", "orchis-dark" };

    for ( const auto& keyword : darkKeywords )
    {
        if ( themeLower.contains( keyword ) )
        {
            return true;
        }
    }
    return false;
}

CommandResult
runCommand( const QString& program, const QStringList& arguments, int timeoutMs )
{
    const auto commandLine = ( QStringList { program } + arguments ).join( ' ' ).toStdString();
    spdlog::debug( "Running: {}", commandLine );

    CommandResult result;
    QProcess process;
    process.setProgram( program );
    process.setArguments( arguments );
    process.start();

    if ( !process.waitForStarted() )
    {
        result.error = QStringLiteral( "%1 could not be started: %2" ).arg( program, process.errorString() );
    }
    else if ( !process.waitForFinished( timeoutMs ) )
    {
        process.kill();
        process.waitForFinished( 1000 );
        result.error = QStringLiteral( "%1 did not finish within %2 s" ).arg( program ).arg( timeoutMs / 1000 );
    }
    else if ( process.exitStatus() != QProcess::NormalExit )
    {
        result.error = QStringLiteral( "%1 crashed" ).arg( program );
    }
    else if ( process.exitCode() != 0 )
    {
        const auto stderrText = QString::fromUtf8( process.readAllStandardError() ).trimmed();
        result.error = QStringLiteral( "%1 exited with code %2" ).arg( program ).arg( process.exitCode() );
        if ( !stderrText.isEmpty() )
        {
            result.error += QStringLiteral( ": " ) + stderrText.section( '\n', 0, 0 );
        }
    }
    else
    {
        result.ok = true;
    }

    result.output = QString::fromUtf8( process.readAllStandardOutput() ).trimmed();
    if ( !result.ok )
    {
        spdlog::warn( "Command failed ({}): {}", commandLine, result.error.toStdString() );
    }
    return result;
}

void
ApplyResult::record( const QString& step, const CommandResult& result, bool optional )
{
    if ( result.ok )
    {
        return;
    }
    if ( optional )
    {
        spdlog::info( "Optional theme step '{}' failed, ignoring: {}", step.toStdString(), result.error.toStdString() );
        return;
    }
    if ( failures == 0 )
    {
        failedStep = step;
        error = result.error;
    }
    ++failures;
}

std::unique_ptr< ThemeManager >
getThemeManager( const QString& desktopEnv )
{
    if ( desktopEnv == "kde" )
    {
        return std::make_unique< KDETheme >();
    }
    else if ( desktopEnv == "gnome" )
    {
        return std::make_unique< GNOMETheme >();
    }
    else if ( desktopEnv == "xfce" )
    {
        return std::make_unique< XFCETheme >();
    }
    else
    {
        spdlog::warn( "Unsupported desktop environment: {}", desktopEnv.toStdString() );
        return nullptr;
    }
}

}  // namespace Themes
