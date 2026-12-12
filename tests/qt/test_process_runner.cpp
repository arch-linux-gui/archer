// ProcessRunner and Updates::Runner against fake programs: small /bin/sh scripts written into a
// QTemporaryDir, standing in for `pkexec archer-helper ...`. No real pkexec, nothing on PATH.

#include "HelperProtocol.h"
#include "utils/ProcessRunner.h"
#include "utils/Updates.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestProcessRunner : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir dir;

    // Writes an executable script with the given body and returns its path.
    QString script( const QString& name, const QByteArray& body )
    {
        const QString path = dir.filePath( name );
        QFile file( path );
        if ( !file.open( QIODevice::WriteOnly | QIODevice::Truncate ) )
        {
            return { };
        }
        file.write( "#!/bin/sh\n" + body + "\n" );
        file.close();
        file.setPermissions( QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner );
        return path;
    }

    struct Run
    {
        QStringList lines;
        ProcessRunner::Result result;
        int finishedCount = 0;
    };

    // Runs program to completion on the event loop and collects what the runner emitted.
    Run run( const QString& program, const QStringList& args = { } )
    {
        ProcessRunner runner;
        QSignalSpy lines( &runner, &ProcessRunner::lineOutput );
        QSignalSpy finished( &runner, &ProcessRunner::finished );

        Run out;
        if ( !runner.start( program, args ) )
        {
            return out;
        }
        if ( !finished.wait( 10000 ) )
        {
            return out;
        }
        // Give a stray second finished() a chance to show up.
        QTest::qWait( 50 );

        for ( const auto& args : lines )
        {
            out.lines << args.at( 0 ).toString();
        }
        out.finishedCount = static_cast< int >( finished.count() );
        out.result = finished.at( 0 ).at( 0 ).value< ProcessRunner::Result >();
        return out;
    }

private Q_SLOTS:
    void initTestCase() { QVERIFY( dir.isValid() ); }

    void success()
    {
        const auto r = run( script( "ok", "echo 'line one'\necho\necho '  line two  '\necho oops >&2\nexit 0" ) );
        QCOMPARE( r.finishedCount, 1 );
        QCOMPARE( r.result.outcome, ProcessRunner::Outcome::Success );
        QCOMPARE( r.result.exitCode, 0 );
        QCOMPARE( r.lines, QStringList( { "line one", "line two", "oops" } ) );
    }

    void finalLineWithoutNewline()
    {
        const auto r = run( script( "unterminated", "printf 'first\\nlast without newline'" ) );
        QCOMPARE( r.result.outcome, ProcessRunner::Outcome::Success );
        QCOMPARE( r.lines, QStringList( { "first", "last without newline" } ) );
    }

    void authDismissed()
    {
        const auto r = run( script( "dismissed", "echo 'Error executing command as another user'\nexit 126" ) );
        QCOMPARE( r.finishedCount, 1 );
        QCOMPARE( r.result.outcome, ProcessRunner::Outcome::AuthDismissed );
        QCOMPARE( r.result.exitCode, 126 );
        QCOMPARE( r.lines, QStringList( { "Error executing command as another user" } ) );
    }

    void authFailed()
    {
        const auto r = run( script( "denied", "exit 127" ) );
        QCOMPARE( r.result.outcome, ProcessRunner::Outcome::AuthFailed );
        QCOMPARE( r.result.exitCode, 127 );
    }

    void helperCodes()
    {
        QCOMPARE( run( script( "locked", "exit 75" ) ).result.outcome, ProcessRunner::Outcome::PacmanLocked );
        QCOMPARE( run( script( "usage", "exit 64" ) ).result.outcome, ProcessRunner::Outcome::Rejected );
        QCOMPARE( run( script( "noperm", "exit 77" ) ).result.outcome, ProcessRunner::Outcome::Rejected );
        QCOMPARE( run( script( "nomirrors", "exit 76" ) ).result.outcome, ProcessRunner::Outcome::NoMirrors );

        const auto failed = run( script( "pacman-error", "echo 'error: failed to commit transaction'\nexit 1" ) );
        QCOMPARE( failed.result.outcome, ProcessRunner::Outcome::Failed );
        QCOMPARE( failed.result.exitCode, 1 );
    }

    void crash()
    {
        const auto r = run( script( "crash", "echo 'about to die'\nkill -KILL $$" ) );
        QCOMPARE( r.finishedCount, 1 );
        QCOMPARE( r.result.outcome, ProcessRunner::Outcome::Crashed );
        QCOMPARE( r.result.exitCode, -1 );
        QCOMPARE( r.lines, QStringList( { "about to die" } ) );
    }

    void failedToStart()
    {
        const auto missing = run( dir.filePath( "does-not-exist" ) );
        QCOMPARE( missing.finishedCount, 1 );
        QCOMPARE( missing.result.outcome, ProcessRunner::Outcome::FailedToStart );
        QVERIFY( !missing.result.errorString.isEmpty() );

        // Present but not executable.
        const QString path = script( "not-executable", "exit 0" );
        QFile::setPermissions( path, QFile::ReadOwner | QFile::WriteOwner );
        QCOMPARE( run( path ).result.outcome, ProcessRunner::Outcome::FailedToStart );
    }

    void oneAtATime()
    {
        ProcessRunner runner;
        QSignalSpy finished( &runner, &ProcessRunner::finished );
        const QString slow = script( "slow", "read line\nexit 0" );

        QVERIFY( runner.start( slow, { } ) );
        QVERIFY( runner.isRunning() );
        QVERIFY( !runner.start( script( "second", "exit 3" ), { } ) );

        // The slow script waits on stdin, which stays open, so it is still running here; the
        // rejected second start() neither replaced it nor produced a finished().
        QVERIFY( !finished.wait( 200 ) );
        QVERIFY( runner.isRunning() );
        // It is killed when the runner (and its QProcess) is destroyed.
    }

    void runnerRunsOnlyTheHelperThroughPkexec()
    {
        // The fake pkexec prints the argv it was given.
        const QString pkexec = script( "pkexec", "for a in \"$@\"; do echo \"arg:$a\"; done\nexit 0" );
        Updates::Runner runner( nullptr, pkexec, "/fake/archer-helper" );
        QSignalSpy lines( &runner, &Updates::Runner::lineOutput );
        QSignalSpy finished( &runner, &Updates::Runner::finished );

        QVERIFY( runner.start( Updates::updateArgs() ) );
        QVERIFY( !runner.start( { "update-mirrorlist", "--country", "DE" } ) );
        QVERIFY( finished.wait( 10000 ) );

        QStringList got;
        for ( const auto& args : lines )
        {
            got << args.at( 0 ).toString();
        }
        QCOMPARE( got, QStringList( { "arg:/fake/archer-helper", "arg:system-update" } ) );
        QCOMPARE( finished.at( 0 ).at( 0 ).value< ProcessRunner::Result >().outcome, ProcessRunner::Outcome::Success );
        QVERIFY( !runner.isRunning() );
    }

    void classify()
    {
        using O = ProcessRunner::Outcome;
        QCOMPARE( ProcessRunner::classify( QProcess::NormalExit, 0 ), O::Success );
        QCOMPARE( ProcessRunner::classify( QProcess::CrashExit, 0 ), O::Crashed );
        QCOMPARE( ProcessRunner::classify( QProcess::NormalExit, HelperProtocol::kPkexecDismissed ), O::AuthDismissed );
        QCOMPARE( ProcessRunner::classify( QProcess::NormalExit, HelperProtocol::kPkexecNotAuthorized ),
                  O::AuthFailed );
        QCOMPARE( ProcessRunner::classify( QProcess::NormalExit, HelperProtocol::kExitPacmanLocked ), O::PacmanLocked );
        QCOMPARE( ProcessRunner::classify( QProcess::NormalExit, 2 ), O::Failed );

        // Every outcome has its own message.
        QStringList messages;
        for ( const O o : { O::Success,
                            O::FailedToStart,
                            O::Crashed,
                            O::AuthDismissed,
                            O::AuthFailed,
                            O::PacmanLocked,
                            O::Rejected,
                            O::NoMirrors,
                            O::Failed } )
        {
            const QString message = ProcessRunner::describe( ProcessRunner::Result { o, 1, "x" } );
            QVERIFY( !messages.contains( message ) );
            messages << message;
        }
    }
};

QTEST_GUILESS_MAIN( TestProcessRunner )
#include "test_process_runner.moc"
