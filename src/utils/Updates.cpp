#include "Updates.h"

#include "HelperProtocol.h"

namespace Updates
{

QString
pkexecProgram()
{
    return QStringLiteral( "/usr/bin/pkexec" );
}

QString
helperProgram()
{
    return QStringLiteral( ARCHER_HELPER_PATH );
}

QStringList
updateArgs()
{
    return { QString::fromLatin1( HelperProtocol::kVerbSystemUpdate ) };
}

QStringList
syncArgs()
{
    return { QString::fromLatin1( HelperProtocol::kVerbRefreshUpdate ) };
}

Runner::Runner( QObject* parent, const QString& pkexec, const QString& helper )
    : QObject( parent )
    , pkexec( pkexec )
    , helper( helper )
    , runner( new ProcessRunner( this ) )
{
    connect( runner, &ProcessRunner::lineOutput, this, &Runner::lineOutput );
    connect( runner, &ProcessRunner::finished, this, &Runner::finished );
}

bool
Runner::isRunning() const
{
    return runner->isRunning();
}

bool
Runner::start( const QStringList& helperArgs )
{
    return runner->start( pkexec, QStringList { helper } + helperArgs );
}

}  // namespace Updates
