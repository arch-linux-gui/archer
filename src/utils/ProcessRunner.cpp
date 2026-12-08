#include "ProcessRunner.h"

#include "HelperProtocol.h"

#include <spdlog/spdlog.h>

namespace
{

void
emitLine( ProcessRunner* runner, const QByteArray& raw )
{
    const QString line = QString::fromUtf8( raw ).trimmed();
    if ( !line.isEmpty() )
    {
        Q_EMIT runner->lineOutput( line );
    }
}

}  // namespace

ProcessRunner::ProcessRunner( QObject* parent )
    : QObject( parent )
    , process( new QProcess( this ) )
{
    qRegisterMetaType< ProcessRunner::Result >();

    process->setProcessChannelMode( QProcess::MergedChannels );
    connect( process, &QProcess::readyReadStandardOutput, this, &ProcessRunner::onReadyRead );
    connect( process, &QProcess::errorOccurred, this, &ProcessRunner::onErrorOccurred );
    connect( process, &QProcess::finished, this, &ProcessRunner::onFinished );
}

bool
ProcessRunner::isRunning() const
{
    return running;
}

bool
ProcessRunner::start( const QString& program, const QStringList& arguments )
{
    if ( running )
    {
        spdlog::warn( "ProcessRunner::start({}) while a process is running; ignoring", program.toStdString() );
        return false;
    }

    running = true;
    pending.clear();
    spdlog::debug( "Executing: {} {}", program.toStdString(), arguments.join( ' ' ).toStdString() );
    process->start( program, arguments );
    return true;
}

ProcessRunner::Outcome
ProcessRunner::classify( QProcess::ExitStatus status, int exitCode )
{
    if ( status == QProcess::CrashExit )
    {
        return Outcome::Crashed;
    }
    switch ( exitCode )
    {
    case 0:
        return Outcome::Success;
    case HelperProtocol::kPkexecDismissed:
        return Outcome::AuthDismissed;
    case HelperProtocol::kPkexecNotAuthorized:
        return Outcome::AuthFailed;
    case HelperProtocol::kExitPacmanLocked:
        return Outcome::PacmanLocked;
    case HelperProtocol::kExitUsage:
    case HelperProtocol::kExitNotPermitted:
        return Outcome::Rejected;
    case HelperProtocol::kExitNoMirrors:
        return Outcome::NoMirrors;
    default:
        return Outcome::Failed;
    }
}

QString
ProcessRunner::describe( const Result& result )
{
    switch ( result.outcome )
    {
    case Outcome::Success:
        return tr( "completed successfully" );
    case Outcome::FailedToStart:
        return tr( "could not be started (%1)" ).arg( result.errorString );
    case Outcome::Crashed:
        return tr( "was terminated unexpectedly" );
    case Outcome::AuthDismissed:
        return tr( "was cancelled: authentication was dismissed" );
    case Outcome::AuthFailed:
        return tr( "was not authorized: authentication failed or was denied" );
    case Outcome::PacmanLocked:
        return tr( "could not start: pacman is already running (database locked)" );
    case Outcome::Rejected:
        return tr( "was rejected by archer-helper (exit code %1)" ).arg( result.exitCode );
    case Outcome::NoMirrors:
        return tr( "found no matching mirrors; the mirror list was not changed" );
    case Outcome::Failed:
        break;
    }
    return tr( "failed (exit code %1)" ).arg( result.exitCode );
}

void
ProcessRunner::onReadyRead()
{
    pending += process->readAllStandardOutput();
    emitCompleteLines();
}

void
ProcessRunner::emitCompleteLines()
{
    qsizetype newline = pending.indexOf( '\n' );
    while ( newline >= 0 )
    {
        emitLine( this, pending.left( newline ) );
        pending.remove( 0, newline + 1 );
        newline = pending.indexOf( '\n' );
    }
}

void
ProcessRunner::flushPending()
{
    pending += process->readAllStandardOutput();
    emitCompleteLines();
    if ( !pending.isEmpty() )
    {
        emitLine( this, pending );
        pending.clear();
    }
}

void
ProcessRunner::onErrorOccurred( QProcess::ProcessError error )
{
    // Only a failed start ends without finished(); every other error is followed by it.
    if ( error != QProcess::FailedToStart || !running )
    {
        return;
    }
    spdlog::error( "Could not start {}: {}", process->program().toStdString(), process->errorString().toStdString() );
    finish( Result { Outcome::FailedToStart, -1, process->errorString() } );
}

void
ProcessRunner::onFinished( int exitCode, QProcess::ExitStatus status )
{
    if ( !running )
    {
        return;
    }
    flushPending();

    Result result;
    result.outcome = classify( status, exitCode );
    result.exitCode = ( status == QProcess::NormalExit ) ? exitCode : -1;
    if ( status == QProcess::CrashExit )
    {
        result.errorString = process->errorString();
    }
    spdlog::debug( "{} finished: exit status {}, code {}",
                   process->program().toStdString(),
                   status == QProcess::NormalExit ? "normal" : "crash",
                   exitCode );
    finish( result );
}

void
ProcessRunner::finish( const Result& result )
{
    running = false;
    Q_EMIT finished( result );
}
