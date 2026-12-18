#pragma once

#include "rendering/processor.h"
#include <QObject>
#include <QThread>
#include <QTemporaryDir>
#include <QTimer>
#include <QElapsedTimer>
#include <QUrl>

class Controller : public QObject {
    Q_OBJECT
    Q_PROPERTY(QUrl original READ original NOTIFY changed)
    Q_PROPERTY(QUrl result READ result NOTIFY changed)
    Q_PROPERTY(QUrl renderedDepth READ renderedDepth NOTIFY changed)
    Q_PROPERTY(QString renderedDepthLabel READ renderedDepthLabel NOTIFY changed)
    Q_PROPERTY(QString sourceSize READ sourceSize NOTIFY changed)
    Q_PROPERTY(QString outputSize READ outputSize NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(QString gpu READ gpu NOTIFY changed)
    Q_PROPERTY(QString vram READ vram NOTIFY changed)
    Q_PROPERTY(QString log READ log NOTIFY changed)
    Q_PROPERTY(QString runtime READ runtime NOTIFY changed)
    Q_PROPERTY(QString guide READ guide NOTIFY changed)
    Q_PROPERTY(QString depthModel READ depthModel NOTIFY changed)
    Q_PROPERTY(bool hasDepthModel READ hasDepthModel CONSTANT)
    Q_PROPERTY(QString elapsed READ elapsed NOTIFY changed)
    Q_PROPERTY(int progress READ progress NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool canSave READ canSave NOTIFY changed)
    Q_PROPERTY(bool canSaveDepth READ canSaveDepth NOTIFY changed)
public:
    explicit Controller(QObject *parent = nullptr);
    ~Controller() override;
    QUrl original() const { return QUrl::fromLocalFile(source_); }
    QUrl result() const { return QUrl::fromLocalFile(result_); }
    QUrl renderedDepth() const { return renderedDepth_.isEmpty() ? QUrl{} : QUrl::fromLocalFile(renderedDepth_); }
    QString renderedDepthLabel() const { return renderedDepthLabel_; }
    QString sourceSize() const;
    QString outputSize() const;
    QString status() const { return status_; }
    QString gpu() const { return gpu_; }
    QString vram() const { return vram_; }
    QString log() const { return log_; }
    QString runtime() const { return runtime_; }
    QString guide() const { return guide_; }
    QString depthModel() const { return depthModel_; }
    bool hasDepthModel() const;
    QString elapsed() const;
    int progress() const { return progress_; }
    bool busy() const { return task_ != Task::None; }
    bool canSave() const;
    bool canSaveDepth() const;

    Q_INVOKABLE void open(const QUrl &url);
    Q_INVOKABLE void paste();
    Q_INVOKABLE void setRuntime(const QUrl &url);
    Q_INVOKABLE void setRuntimePath(const QString &path);
    Q_INVOKABLE void setGuide(const QUrl &url);
    Q_INVOKABLE void setDepthModel(const QUrl &url);
    Q_INVOKABLE void setScale(int scale);
    Q_INVOKABLE void setLayers(int count);
    Q_INVOKABLE void setLive(bool enabled);
    Q_INVOKABLE void setTuning(double intensity, double structure, double tone, double skin,
                              int style, double color, double transfer, double paperWhite, bool autoMask);
    Q_INVOKABLE void probe();
    Q_INVOKABLE void render();
    Q_INVOKABLE void cancel();
    Q_INVOKABLE void save(const QUrl &url, int opacity);
    Q_INVOKABLE void saveDepth(const QUrl &url);
signals:
    void changed();
private:
    enum class Task { None, Info, Probe, Preview, Render, Save, SaveDepth };
    void load(const QImage &image);
    void invalidate(bool depthChanged = false);
    void clearRenderedDepth();
    void schedulePreview();
    void start(Task task, QStringList arguments);
    void startRender(bool preview);
    void appendLog(const QString &line);
    void finish(int exitCode);
    void setStatus(const QString &status);
    QString temporaryImage();
    QTemporaryDir scratch_;
    QThread *job_ = nullptr;
    int jobCode_ = 0;
    std::unique_ptr<tp::GPUContext> context_;
    QTimer previewTimer_, elapsedTimer_, deadline_;
    QElapsedTimer time_;
    QString source_, result_, workerResult_, runtime_, guide_, depthModel_, cachedDepth_;
    QString renderedDepth_, renderedDepthLabel_, pendingDepth_, pendingDepthLabel_, deferredDepth_;
    QString status_, gpu_, vram_, log_, detail_;
    QSize size_;
    Task task_ = Task::None;
    int scale_ = 1, progress_ = 0, serial_ = 0;
    qint64 elapsedMs_ = -1;
    tp::NeuralOptions tuning_;
    bool finalResult_ = false, verified_ = false, cancelled_ = false, timedOut_ = false;
    bool live_ = false, pendingPreview_ = false;
};
