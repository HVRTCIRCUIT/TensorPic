#include "application/controller.h"
#include "application/commands.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QRegularExpression>
#include <QSettings>
#include <algorithm>
#include <functional>
#include <cstdio>

namespace {
thread_local std::function<void(const QString &)> *jobLog = nullptr;
QtMessageHandler previousHandler = nullptr;

void routeLog(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (jobLog)
        (*jobLog)(message);
    else if (previousHandler)
        previousHandler(type, context, message);
    else if (qEnvironmentVariableIsSet("QT_FORCE_STDERR_LOGGING"))
        std::fprintf(stderr, "%s\n", message.toUtf8().constData());
    else
        OutputDebugStringW((message + '\n').toStdWString().c_str());
}

QString dimensions(QSize size)
{
    return size.isEmpty() ? QStringLiteral("—") : QStringLiteral("%1 × %2").arg(size.width()).arg(size.height());
}
}

Controller::Controller(QObject *parent) : QObject(parent)
{
    runtime_ = QSettings().value("runtime").toString();
    if (!QFileInfo::exists(runtime_)) {
        QDir path(QCoreApplication::applicationDirPath());
        do {
            if (QFileInfo(path.filePath("streamline/nvngx_dlssnr.dll")).isFile()) {
                runtime_ = path.filePath("streamline");
                break;
            }
        } while (path.cdUp());
    }
    status_ = tr("DLSS NR not checked");
    previousHandler = qInstallMessageHandler(routeLog);
    previewTimer_.setSingleShot(true);
    previewTimer_.setInterval(550);
    connect(&previewTimer_, &QTimer::timeout, this, [this] {
        if (busy()) {
            pendingPreview_ = true;
            return;
        }
        startRender(true);
    });
    elapsedTimer_.setInterval(150);
    connect(&elapsedTimer_, &QTimer::timeout, this, &Controller::changed);
    deadline_.setSingleShot(true);
    connect(&deadline_, &QTimer::timeout, this, [this] {
        timedOut_ = true;
        if (job_)
            job_->requestInterruption();
    });
    QTimer::singleShot(0, this, [this] { if (!busy()) start(Task::Info, {"info"}); });
}

Controller::~Controller()
{
    if (job_) {
        job_->requestInterruption();
        job_->wait();
        delete job_;
    }
    qInstallMessageHandler(previousHandler);
}

QString Controller::sourceSize() const { return dimensions(size_); }

QString Controller::outputSize() const
{
    if (size_.isEmpty())
        return dimensions({});
    try {
        return dimensions(tp::outputSize(size_, scale_));
    } catch (const std::exception &) {
        return tr("%1 × %2 exceeds 16384").arg(size_.width() * scale_).arg(size_.height() * scale_);
    }
}

QString Controller::elapsed() const
{
    const auto ms = busy() && time_.isValid() ? time_.elapsed() : elapsedMs_;
    return ms < 0 ? QStringLiteral("—") : QStringLiteral("%1 s").arg(ms / 1000.0, 0, 'f', 1);
}

bool Controller::canSave() const { return !busy() && finalResult_ && !result_.isEmpty(); }
void Controller::setStatus(const QString &value)
{
    status_ = value;
    emit changed();
}

QString Controller::temporaryImage()
{
    if (!scratch_.isValid())
        tp::fail("Cannot create the application's temporary workspace");
    return QDir(scratch_.path()).filePath(QStringLiteral("image-%1.png").arg(++serial_));
}

void Controller::load(const QImage &image)
{
    const auto file = temporaryImage();
    tp::writeImage(image, file);
    if (!busy() && !source_.isEmpty())
        QFile::remove(source_);
    source_ = file;
    size_ = image.size();
    invalidate();
    setStatus(tr("Image ready"));
}

void Controller::open(const QUrl &url)
{
    if (!url.isLocalFile())
        return;
    try {
        load(tp::readImage(url.toLocalFile()));
    } catch (const std::exception &e) {
        setStatus(QString::fromUtf8(e.what()));
    }
}

void Controller::paste()
{
    try {
        const auto image = QGuiApplication::clipboard()->image();
        if (image.isNull())
            tp::fail("Clipboard does not contain an image");
        load(tp::normalizeImage(image));
    } catch (const std::exception &e) {
        setStatus(QString::fromUtf8(e.what()));
    }
}

void Controller::setRuntime(const QUrl &url)
{
    if (url.isLocalFile())
        setRuntimePath(url.toLocalFile());
}

void Controller::setRuntimePath(const QString &path)
{
    QString selected;
    if (!path.trimmed().isEmpty()) {
        const QFileInfo entry(QDir::fromNativeSeparators(path.trimmed()));
        selected = entry.absoluteFilePath();
        selected = QDir::cleanPath(selected);
    }
    if (selected == runtime_)
        return;
    runtime_ = selected;
    QSettings().setValue("runtime", runtime_);
    invalidate();
    setStatus(runtime_.isEmpty() ? tr("Select a runtime folder in Settings")
                                 : tr("Runtime selected. Probe to verify feature 18."));
}

void Controller::setScale(int scale)
{
    scale_ = scale;
    emit changed();
}

void Controller::setLayers(int count)
{
    if (count < 1 || count > 8 || count == tuning_.layers)
        return;
    tuning_.layers = count;
    invalidate();
    emit changed();
}

void Controller::setLive(bool enabled)
{
    live_ = enabled;
    if (enabled) {
        if (result_.isEmpty())
            schedulePreview();
    } else {
        pendingPreview_ = false;
        previewTimer_.stop();
        if (task_ == Task::Preview)
            cancel();
    }
}

void Controller::setTuning(double intensity, double structure, double tone, double skin,
                           int style, double color, double transfer, double paperWhite, bool autoMask)
{
    auto next = tuning_;
    next.intensity = static_cast<float>(intensity);
    next.structure = static_cast<float>(structure);
    next.tone = static_cast<float>(tone);
    next.skin = static_cast<float>(skin);
    next.style = static_cast<unsigned>(style);
    next.color = static_cast<float>(color);
    next.transfer = static_cast<float>(transfer);
    next.paperWhite = static_cast<float>(paperWhite);
    next.autoMask = autoMask;
    if (next == tuning_)
        return;
    tuning_ = next;
    invalidate();
    emit changed();
}

void Controller::invalidate()
{
    if (!busy() && !result_.isEmpty())
        QFile::remove(result_);
    result_.clear();
    finalResult_ = false;
    if (task_ == Task::Preview || task_ == Task::Render || task_ == Task::Probe) {
        cancelled_ = true;
        if (job_)
            job_->requestInterruption();
    }
    schedulePreview();
}

void Controller::schedulePreview()
{
    if (live_ && !source_.isEmpty() && !runtime_.isEmpty())
        previewTimer_.start();
}

void Controller::start(Task task, QStringList arguments)
{
    cancelled_ = timedOut_ = verified_ = false;
    elapsedMs_ = -1;
    progress_ = 0;
    task_ = task;
    log_.clear();
    detail_.clear();
    time_.start();
    elapsedTimer_.start();
    deadline_.start(180000 * (task == Task::Render || task == Task::Preview ? tuning_.layers : 1));
    setStatus(task == Task::Info ? tr("Reading GPU diagnostics") :
              task == Task::Save ? tr("Compositing and saving") : tr("Starting NGX feature 18"));
    arguments.prepend("TensorPic");
    job_ = QThread::create([this, arguments] {
        std::function<void(const QString &)> log = [this](const QString &message) {
            QMetaObject::invokeMethod(this, [this, message] { appendLog(message); }, Qt::QueuedConnection);
        };
        jobLog = &log;
        jobCode_ = tp::runCommand(arguments, context_);
        jobLog = nullptr;
    });
    connect(job_, &QThread::finished, this, [this] {
        job_->wait();
        job_->deleteLater();
        job_ = nullptr;
        finish(jobCode_);
    });
    job_->start();
}

void Controller::startRender(bool preview)
{
    if (busy() || source_.isEmpty())
        return;
    if (runtime_.isEmpty()) {
        setStatus(tr("Select a runtime folder in Settings"));
        return;
    }
    try {
        if (!preview)
            tp::outputSize(size_, scale_);
        workerResult_ = temporaryImage();
        QStringList args{"render", "-r", runtime_, "-i", source_, "-o", workerResult_,
                         "--layers", QString::number(tuning_.layers),
                         "--intensity", QString::number(tuning_.intensity),
                         "--structure", QString::number(tuning_.structure),
                         "--tone", QString::number(tuning_.tone)};
        args << "--skin" << QString::number(tuning_.skin)
                 << "--style" << QString::number(tuning_.style)
                 << "--color" << QString::number(tuning_.color)
                 << "--transfer" << QString::number(tuning_.transfer)
                 << "--paper-white" << QString::number(tuning_.paperWhite)
                 << "--auto-mask" << (tuning_.autoMask ? "1" : "0");
        if (preview)
            args << "--preview" << "--frames" << "2";
        start(preview ? Task::Preview : Task::Render, args);
    } catch (const std::exception &e) {
        setStatus(QString::fromUtf8(e.what()));
    }
}

void Controller::render()
{
    previewTimer_.stop();
    pendingPreview_ = false;
    startRender(false);
}

void Controller::probe()
{
    if (busy())
        return;
    try {
        QStringList arguments{"probe", "-r", runtime_};
        start(Task::Probe, arguments);
    } catch (const std::exception &e) {
        setStatus(QString::fromUtf8(e.what()));
    }
}

void Controller::cancel()
{
    pendingPreview_ = false;
    previewTimer_.stop();
    if (busy()) {
        cancelled_ = true;
        if (job_)
            job_->requestInterruption();
    }
}

void Controller::save(const QUrl &url, int opacity)
{
    if (!canSave() || !url.isLocalFile())
        return;
    try {
        tp::outputSize(size_, scale_);
        start(Task::Save, {"composite", "-i", source_, "--neural", result_, "-o", url.toLocalFile(),
                           "--scale", QString::number(scale_), "--opacity", QString::number(opacity)});
    } catch (const std::exception &e) {
        setStatus(QString::fromUtf8(e.what()));
    }
}

void Controller::appendLog(const QString &message)
{
    static const QRegularExpression frame(QStringLiteral("^NR frame (\\d+)/(\\d+)"));
    static const QRegularExpression layer(QStringLiteral("layer (\\d+)/(\\d+)"));
    for (const auto &part : message.split('\n')) {
        const QString line = part.trimmed();
        log_ += line + '\n';
        if (log_.size() > 32000)
            log_ = log_.right(24000);
        if (line.startsWith("GPU:"))
            gpu_ = line.mid(5);
        else if (line.startsWith("VRAM "))
            vram_ = line.section(": ", 1);
        else if (line.startsWith("ERROR "))
            detail_ = line.mid(6);
        else if (line.startsWith("NR_VERIFIED feature=18"))
            verified_ = true;
        const auto match = frame.match(line);
        if (match.hasMatch()) {
            progress_ = 20 + 70 * match.captured(1).toInt() / match.captured(2).toInt();
            const auto currentLayer = layer.match(line);
            status_ = currentLayer.hasMatch()
                ? tr("DLSS Neural Rendering · layer %1/%2").arg(currentLayer.captured(1), currentLayer.captured(2))
                : tr("Evaluating DLSS Neural Rendering");
        }
    }
    emit changed();
}

void Controller::finish(int exitCode)
{
    elapsedTimer_.stop();
    deadline_.stop();
    elapsedMs_ = time_.elapsed();
    const Task completed = task_;
    task_ = Task::None;
    if (timedOut_) {
        status_ = tr("Render exceeded its time limit");
    } else if (cancelled_) {
        status_ = tr("Cancelled");
    } else if (exitCode != 0) {
        status_ = detail_.isEmpty() ? tr("Processing failed (exit %1)").arg(exitCode) : detail_;
    } else if (completed == Task::Info) {
        status_ = tr("DLSS NR not checked");
    } else if (completed == Task::Save) {
        status_ = tr("Image saved");
        progress_ = 100;
    } else if (!verified_) {
        status_ = tr("Processing returned without proof of feature 18 execution");
    } else if (completed == Task::Probe) {
        status_ = tr("DLSS NR feature 18 verified on the test frame");
        progress_ = 100;
    } else if (QFile::exists(workerResult_)) {
        if (!result_.isEmpty())
            QFile::remove(result_);
        result_ = workerResult_;
        workerResult_.clear();
        finalResult_ = completed == Task::Render;
        status_ = finalResult_ ? tr("DLSS NR render complete") : tr("DLSS NR preview complete");
        progress_ = 100;
    } else {
        status_ = tr("Processing did not produce an output image");
    }
    if (!workerResult_.isEmpty()) {
        QFile::remove(workerResult_);
        workerResult_.clear();
    }
    if (progress_ != 100)
        progress_ = 0;
    emit changed();
    if (pendingPreview_) {
        pendingPreview_ = false;
        schedulePreview();
    }
}
