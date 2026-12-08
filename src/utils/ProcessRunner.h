#ifndef PROCESSRUNNER_H
#define PROCESSRUNNER_H

#include <QByteArray>
#include <QMetaType>
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

// Runs one program at a time, asynchronously, on QProcess's signals: no threads, no waitFor*,
// nothing blocks the GUI thread. Merged stdout/stderr is emitted line by line (trimmed, empty
// lines skipped, including a last line without a trailing newline), then finished() with an
// Outcome that tells apart the ways `pkexec archer-helper ...` can end.
class ProcessRunner : public QObject
{
    Q_OBJECT

public:
    enum class Outcome
    {
        Success,
        FailedToStart,  // the program could not be started (missing, not executable)
        Crashed,  // the program was killed by a signal
        AuthDismissed,  // pkexec 126: the authentication dialog was dismissed
        AuthFailed,  // pkexec 127: not authorized, or authentication failed
        PacmanLocked,  // archer-helper: the pacman database is locked (pacman is running)
        Rejected,  // archer-helper: refused the request (bad argument, not run via pkexec)
        NoMirrors,  // archer-helper: reflector found no mirrors; mirrorlist unchanged
        Failed,  // any other non-zero exit code
    };
    Q_ENUM( Outcome )

    struct Result
    {
        Outcome outcome = Outcome::Success;
        int exitCode = 0;
        QString errorString;
    };

    explicit ProcessRunner( QObject* parent = nullptr );
    ~ProcessRunner() override = default;

    [[nodiscard]] bool isRunning() const;

    // Starts program with arguments (no shell). Returns false, and does nothing, if a process is
    // already running. Otherwise finished() is emitted exactly once, also when the start fails.
    [[nodiscard]] bool start( const QString& program, const QStringList& arguments );

    // Pure: maps how the process ended to an Outcome.
    [[nodiscard]] static Outcome classify( QProcess::ExitStatus status, int exitCode );

    // A short user-facing explanation of a result, for the activity log and toasts.
    [[nodiscard]] static QString describe( const Result& result );

Q_SIGNALS:
    void lineOutput( const QString& line );
    void finished( const ProcessRunner::Result& result );

private:
    void onReadyRead();
    void onErrorOccurred( QProcess::ProcessError error );
    void onFinished( int exitCode, QProcess::ExitStatus status );
    void emitCompleteLines();
    void flushPending();
    void finish( const Result& result );

    QProcess* process = nullptr;
    QByteArray pending;
    bool running = false;
};

Q_DECLARE_METATYPE( ProcessRunner::Result )

#endif  // PROCESSRUNNER_H
