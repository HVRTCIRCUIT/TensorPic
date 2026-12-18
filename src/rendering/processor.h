#pragma once
#include "dlss/ngx.h"

namespace tp {
QImage readImage(const QString &path);
QImage normalizeImage(QImage image);
QString outputImageSuffix(const QString &path);
void writeImage(const QImage &image, const QString &path);
QSize outputSize(QSize input, int factor);
void reportGPU(const GPUContext &gpu);
QImage renderNeural(GPUContext &gpu, const QImage &input, const QImage &depth,
                    const QString &runtime, const NeuralOptions &options, int opacity = 100,
                    QSize output = {}, RuntimeMode mode = RuntimeMode::Direct,
                    QImage *depthPreview = nullptr);
QImage composite(GPUContext &gpu, const QImage &source, const QImage &neural, QSize output, int opacity);
void compositorSelfTest(GPUContext &gpu);
}
