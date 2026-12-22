#include "application/controller.h"
#include <QGuiApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTimer>

#ifdef TP_PORTABLE
#include <QPluginLoader>
#include <windows.h>
#include <string>
#endif

namespace {
#ifdef TP_PORTABLE
bool preparePortableQt()
{
    std::wstring executable(32768, L'\0');
    const DWORD length = GetModuleFileNameW(nullptr, executable.data(), DWORD(executable.size()));
    if (!length || length == executable.size()) {
        MessageBoxW(nullptr, L"Could not determine the TensorPic application folder.",
                    L"TensorPic", MB_OK | MB_ICONERROR);
        return false;
    }

    const QString appDirectory = QFileInfo(QString::fromWCharArray(executable.data(), length)).absolutePath();
    const QString pluginDirectory = appDirectory + QStringLiteral("/plugins");
    QPluginLoader windowsPlugin(pluginDirectory + QStringLiteral("/platforms/qwindows.dll"));
    if (!windowsPlugin.load()) {
        const auto message = QStringLiteral("Could not load the Windows plugin. Extract the entire ZIP "
                                            "and start TensorPic from the extracted folder.\n\n%1")
                                 .arg(windowsPlugin.errorString()).toStdWString();
        MessageBoxW(nullptr, message.c_str(), L"TensorPic", MB_OK | MB_ICONERROR);
        return false;
    }

    qunsetenv("QT_PLUGIN_PATH");
    qunsetenv("QT_QPA_PLATFORM_PLUGIN_PATH");
    qputenv("QT_QPA_PLATFORM", "windows");
    QCoreApplication::setLibraryPaths({pluginDirectory});
    return true;
}
#endif

bool verifyLayout(QQuickWindow &window)
{
    const auto *viewport = window.findChild<QQuickItem *>("imageViewport");
    const auto *sidebar = window.findChild<QQuickItem *>("settingsSidebar");
    const auto *canvas = window.findChild<QQuickItem *>("imageCanvas");
    const auto *actions = window.findChild<QQuickItem *>("renderActions");
    if (!viewport || !sidebar || !canvas || !actions) {
        qCritical("GUI smoke test could not find the viewport, sidebar or Render controls");
        return false;
    }

    const bool valid = viewport->width() >= window.width() / 2.0 &&
                       sidebar->width() >= 200 && sidebar->width() <= 320 &&
                       viewport->x() + viewport->width() <= sidebar->x() + 1 &&
                       actions->mapToItem(sidebar, QPointF(0, actions->height())).y() <= sidebar->height() + 1 &&
                       canvas->isVisible() && canvas->width() > 100 && canvas->height() > 100 &&
                       canvas->width() <= viewport->width() + 1 && canvas->height() <= viewport->height() + 1;
    if (!valid || window.grabWindow().isNull()) {
        qCritical("GUI layout failed at %dx%d: viewport %.0fx%.0f, sidebar %.0f, image %.0fx%.0f",
                  window.width(), window.height(), viewport->width(), viewport->height(),
                  sidebar->width(), canvas->width(), canvas->height());
        return false;
    }
    qInfo("GUI layout verified at %dx%d: viewport %.0fx%.0f, sidebar %.0f, image %.0fx%.0f",
          window.width(), window.height(), viewport->width(), viewport->height(),
          sidebar->width(), canvas->width(), canvas->height());
    return true;
}
}

int main(int argc, char **argv)
{
#ifdef TP_PORTABLE
    if (!preparePortableQt())
        return 2;
#endif
    QGuiApplication app(argc, argv);
    app.setOrganizationName("TensorPic");
    app.setApplicationName("TensorPic");
    for (const auto *path : {":/resources/fonts/Manrope-Variable.ttf",
                            ":/resources/fonts/IBMPlexMono-Regular.ttf",
                            ":/resources/fonts/MaterialSymbolsRounded-Variable.ttf"}) {
        const int fontId = QFontDatabase::addApplicationFont(QString::fromLatin1(path));
        if (fontId < 0) {
            qWarning("Could not load bundled font: %s", path);
            continue;
        }
        qInfo().noquote() << "Loaded font:" << QFontDatabase::applicationFontFamilies(fontId).join(", ");
    }
    auto interfaceFont = app.font();
    interfaceFont.setFamily(QStringLiteral("Manrope"));
    app.setFont(interfaceFont);
    QCommandLineParser parser;
    parser.addHelpOption();
    parser.addOption({"smoke-test", "Open an image, verify the layout at two window sizes, then exit."});
    parser.addOption({"smoke-nr", "Probe and render the supplied image directly in the GUI process, then exit."});
    parser.addPositionalArgument("image", "Optional PNG, JPEG or WebP to open.");
    parser.process(app);
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D12);
    Controller controller;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("appController", &controller);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app,
                     [] { QCoreApplication::exit(2); }, Qt::QueuedConnection);
    engine.loadFromModule("TensorPic", "Main");
    if (!parser.positionalArguments().isEmpty())
        controller.open(QUrl::fromLocalFile(QFileInfo(parser.positionalArguments().first()).absoluteFilePath()));
    if (parser.isSet("smoke-test")) {
        QTimer::singleShot(1200, &app, [&app, &controller, &engine] {
            const auto roots = engine.rootObjects();
            auto *window = roots.isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(roots.first());
            if (!window || controller.original().isEmpty()) {
                qCritical("GUI smoke test requires a window and an input image");
                app.exit(4);
                return;
            }
            window->resize(1480, 820);
            QTimer::singleShot(200, window, [&app, window] {
                if (!verifyLayout(*window)) {
                    app.exit(4);
                    return;
                }
                window->resize(window->minimumWidth(), window->minimumHeight());
                QTimer::singleShot(200, window, [&app, window] {
                    app.exit(verifyLayout(*window) ? 0 : 4);
                });
            });
        });
    }
    if (parser.isSet("smoke-nr")) {
        auto *timer = new QTimer(&app);
        const auto exports = std::make_shared<QTemporaryDir>();
        if (!exports->isValid())
            return 4;
        QObject::connect(timer, &QTimer::timeout, &app, [&app, &controller, &engine, timer, exports, phase = 0,
                                                         previewWait = 0]() mutable {
            if (controller.busy())
                return;
            const auto roots = engine.rootObjects();
            auto *window = roots.isEmpty() ? nullptr : qobject_cast<QQuickWindow *>(roots.first());
            auto *saveButton = window ? window->findChild<QQuickItem *>("saveImageButton") : nullptr;
            auto *liveButton = window ? window->findChild<QQuickItem *>("livePreviewCheckbox") : nullptr;
            if (!saveButton || !liveButton) {
                app.exit(4);
                return;
            }
            const auto imagePath = QDir(exports->path()).filePath("image.png");
            if (phase == 0) {
                if (controller.canSave() || saveButton->isEnabled()) {
                    qCritical("Image saving must be disabled before Render");
                    app.exit(4);
                    return;
                }
                controller.probe();
            } else if (phase == 1) {
                if (!controller.status().contains("verified")) {
                    qCritical().noquote() << controller.log();
                    app.exit(4);
                    return;
                }
                controller.render();
            } else if (phase == 2) {
                qInfo().noquote() << controller.log();
                if (!controller.canSave() || !saveButton->isEnabled() ||
                    QImage(controller.result().toLocalFile()).isNull()) {
                    qCritical("Render did not produce a saveable image");
                    app.exit(4);
                    return;
                }
                controller.setScale(2);
                controller.save(QUrl::fromLocalFile(imagePath), 100);
            } else if (phase == 3) {
                const QImage saved(imagePath);
                if (!controller.canSave() || saved.isNull() ||
                    saved.size() != QImage(controller.original().toLocalFile()).size() * 2 ||
                    !QMetaObject::invokeMethod(liveButton, "click")) {
                    qCritical("Image export or Live Preview toggle failed");
                    app.exit(4);
                    return;
                }
                controller.setTuning(0.8, 1, 1, 1, 0, 1, 1, 1, false);
                previewWait = 0;
            } else if (phase == 4) {
                if (!controller.status().contains("preview complete") && ++previewWait < 50)
                    return;
                if (!controller.status().contains("preview complete") ||
                    QImage(controller.result().toLocalFile()).isNull() || controller.canSave()) {
                    qCritical("Live Preview failed");
                    app.exit(4);
                    return;
                }
                controller.open(controller.original());
                if (!controller.result().isEmpty() || controller.canSave()) {
                    qCritical("Result from the previous image was not cleared");
                    app.exit(4);
                    return;
                }
                previewWait = 0;
            } else {
                if (!controller.status().contains("preview complete") && ++previewWait < 50)
                    return;
                const bool valid = controller.status().contains("preview complete") &&
                                   !QImage(controller.result().toLocalFile()).isNull() && !controller.canSave();
                if (valid)
                    qInfo("GUI render, image export, Live Preview and reload passed");
                else
                    qCritical("Live Preview failed after reloading the image");
                app.exit(valid ? 0 : 4);
                timer->stop();
            }
            ++phase;
        });
        timer->start(100);
    }
    return app.exec();
}
