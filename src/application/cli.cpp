#include "application/commands.h"
#include <QCoreApplication>

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    app.setApplicationName("tensorpic-cli");
    std::unique_ptr<tp::GPUContext> context;
    return tp::runCommand(app.arguments(), context);
}
