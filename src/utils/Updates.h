#ifndef UPDATES_H
#define UPDATES_H

#include "ProcessRunner.h"

#include <QObject>
#include <QString>
#include <QStringList>

namespace Updates
{

// The program that elevates (pkexec) and the only program it is asked to run as root.
QString pkexecProgram();
QString helperProgram();

// Pure: archer-helper's arguments for a full system upgrade (verb system-update). The helper
// runs pacman -Syu, or -Syyu if pacman.conf or a mirrorlist changed since the last database
// sync; that is decided on the root side, the GUI can't ask for it. There is deliberately no
// refresh-only (-Syy) variant: refreshing the databases without upgrading leaves the system
// open to partial upgrades. DE-agnostic: pkexec talks to whichever polkit agent the desktop
// environment provides.
QStringList updateArgs();

// Runs `pkexec archer-helper <args>` asynchronously (see ProcessRunner), one operation at a
// time. Used for the system update buttons and by MirrorlistPage. pkexec is only ever asked to
// run the helper; what the helper accepts is checked on the root side (src/helper).
class Runner : public QObject
{
    Q_OBJECT

public:
    // pkexec and helper are pkexecProgram() and helperProgram() except in tests.
    explicit Runner( QObject* parent = nullptr,
                     const QString& pkexec = pkexecProgram(),
                     const QString& helper = helperProgram() );

    [[nodiscard]] bool isRunning() const;

    // Returns false, without starting anything, if an operation is already running.
    [[nodiscard]] bool start( const QStringList& helperArgs );

Q_SIGNALS:
    void lineOutput( const QString& line );
    void finished( const ProcessRunner::Result& result );

private:
    QString pkexec;
    QString helper;
    ProcessRunner* runner = nullptr;
};

}  // namespace Updates

#endif  // UPDATES_H
