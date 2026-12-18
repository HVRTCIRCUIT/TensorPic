#pragma once
#include "gpu/gpu.h"
#include <memory>

namespace tp {
enum class RuntimeMode { Driver, Direct };

struct NeuralOptions {
    float intensity = 1.0f;
    float structure = 1.0f;
    float tone = 1.0f;
    float skin = 1.0f;
    float color = 1.0f;
    float transfer = 1.0f;
    float paperWhite = 1.0f;
    bool autoMask = false;
    unsigned style = 0;
    int frames = 4;
    int layers = 1;

    bool operator==(const NeuralOptions &) const = default;
};

QString fileVersion(const QString &path);

class DLSSRuntime {
public:
    DLSSRuntime(GPUContext &gpu, const QString &directory, RuntimeMode mode);
    ~DLSSRuntime();
    void create(QSize size, const NeuralOptions &options);
    void evaluate(ID3D12Resource *color, ID3D12Resource *depth, ID3D12Resource *motion,
                  ID3D12Resource *output, bool reset);
private:
    void init(const QString &directory, RuntimeMode mode);
    struct State;
    std::unique_ptr<State> state_;
};
}
