#pragma once
#include "gpu/gpu.h"
#include <QStringList>
#include <memory>

namespace tp {
int runCommand(const QStringList &arguments, std::unique_ptr<GPUContext> &context);
}
