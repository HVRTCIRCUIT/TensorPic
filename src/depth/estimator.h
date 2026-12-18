#pragma once
#include "gpu/gpu.h"

namespace tp {
QImage estimateDepth(GPUContext &gpu, const QImage &source, const QString &model);
}
