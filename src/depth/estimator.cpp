#include "depth/estimator.h"

#include <dml_provider_factory.h>
#define ORT_API_MANUAL_INIT
#include <onnxruntime_cxx_api.h>

#include <QColorSpace>
#include <QDebug>
#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace tp {
QImage estimateDepth(GPUContext &gpu, const QImage &source, const QString &model)
{
    const auto *ort = OrtGetApiBase();
    const auto *runtimeApi = ort->GetApi(ORT_API_VERSION);
    if (!runtimeApi)
        fail(QStringLiteral("ONNX Runtime %1 does not provide API %2")
             .arg(QString::fromLatin1(ort->GetVersionString())).arg(ORT_API_VERSION));
    Ort::InitApi(runtimeApi);
    ComPtr<IDMLDevice> device;
    check(DMLCreateDevice(gpu.device(), DML_CREATE_DEVICE_FLAG_NONE, IID_PPV_ARGS(&device)),
          "DMLCreateDevice");
    const void *api = nullptr;
    Ort::ThrowOnError(Ort::GetApi().GetExecutionProviderApi("DML", ORT_API_VERSION, &api));
    if (!api)
        fail("ONNX Runtime has no DirectML provider API");
    const auto &dml = *static_cast<const OrtDmlApi *>(api);

    Ort::Env env(ORT_LOGGING_LEVEL_WARNING, "TensorPic depth");
    Ort::SessionOptions options;
    options.DisableMemPattern();
    options.SetExecutionMode(ORT_SEQUENTIAL);
    options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
    Ort::ThrowOnError(dml.SessionOptionsAppendExecutionProvider_DML1(options, device.Get(), gpu.queue()));
    const auto path = model.toStdWString();
    Ort::Session session(env, path.c_str(), options);
    if (session.GetInputCount() != 1 || session.GetOutputCount() != 1)
        fail("Expected a Depth Anything V2 ONNX graph with one input and one output");
    Ort::AllocatorWithDefaultOptions allocator;
    auto inputName = session.GetInputNameAllocated(0, allocator);
    auto outputName = session.GetOutputNameAllocated(0, allocator);
    auto inputType = session.GetInputTypeInfo(0);
    const auto info = inputType.GetTensorTypeAndShapeInfo();
    const auto declared = info.GetShape();
    if (info.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
        declared.size() != 4 || (declared[0] != 1 && declared[0] != -1) || declared[1] != 3)
        fail("Expected a float32 RGB NCHW input tensor");

    // Bound work for ultra-wide images while preserving aspect ratio for dynamic exports.
    const double ratio = 518.0 / std::min(source.width(), source.height());
    auto dimension = [ratio](int64_t fixed, int value) {
        const auto count = fixed > 0 ? fixed : 14 * std::clamp(std::lround(value * ratio / 14), 1L, 64L);
        if (count < 14 || count > 1536 || count % 14 != 0)
            fail("Model input dimensions must be multiples of 14 in 14..1536");
        return static_cast<int>(count);
    };
    const int width = dimension(declared[3], source.width());
    const int height = dimension(declared[2], source.height());
    const auto resized = source.scaled(width, height, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                               .convertToFormat(QImage::Format_RGBA8888);
    if (resized.isNull())
        fail("Cannot allocate model input image");
    const size_t plane = static_cast<size_t>(width) * height;
    std::vector<float> values(plane * 3);
    constexpr std::array mean{0.485f, 0.456f, 0.406f};
    constexpr std::array deviation{0.229f, 0.224f, 0.225f};
    for (int y = 0; y < height; ++y) {
        const auto *pixels = resized.constScanLine(y);
        for (int x = 0; x < width; ++x)
            for (int c = 0; c < 3; ++c)
                values[c * plane + static_cast<size_t>(y) * width + x] =
                    (pixels[x * 4 + c] / 255.0f - mean[c]) / deviation[c];
    }
    const std::array<int64_t, 4> shape{1, 3, height, width};
    const auto host = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    auto tensor = Ort::Value::CreateTensor<float>(host, values.data(), values.size(), shape.data(), shape.size());
    const char *inputs[]{inputName.get()};
    const char *outputs[]{outputName.get()};
    qInfo().noquote() << "Depth Anything V2: ONNX Runtime DirectML on" << gpu.adapterName() << width << 'x' << height;
    auto prediction = session.Run(Ort::RunOptions{nullptr}, inputs, &tensor, 1, outputs, 1);
    const auto resultInfo = prediction[0].GetTensorTypeAndShapeInfo();
    const auto geometry = resultInfo.GetShape();
    if (resultInfo.GetElementType() != ONNX_TENSOR_ELEMENT_DATA_TYPE_FLOAT ||
        (geometry.size() != 3 && geometry.size() != 4) || geometry[0] != 1 ||
        (geometry.size() == 4 && geometry[1] != 1))
        fail("Expected a float32 depth tensor with one plane");
    const auto outH = geometry[geometry.size() - 2];
    const auto outW = geometry.back();
    if (outW <= 0 || outH <= 0 || outW > 4096 || outH > 4096)
        fail("ONNX depth output dimensions are out of range");
    const float *raw = prediction[0].GetTensorData<float>();
    const auto count = resultInfo.GetElementCount();
    float minimum = std::numeric_limits<float>::infinity();
    float maximum = -minimum;
    for (size_t i = 0; i < count; ++i) {
        if (!std::isfinite(raw[i]))
            fail("Depth Anything returned non-finite depth");
        minimum = std::min(minimum, raw[i]);
        maximum = std::max(maximum, raw[i]);
    }
    if (maximum - minimum < 1e-6f)
        fail("Depth Anything returned a constant map for this image");
    QImage guide(static_cast<int>(outW), static_cast<int>(outH), QImage::Format_Grayscale16);
    if (guide.isNull())
        fail("Cannot allocate output depth image");
    for (int y = 0; y < guide.height(); ++y) {
        auto *row = reinterpret_cast<quint16 *>(guide.scanLine(y));
        for (int x = 0; x < guide.width(); ++x)
            row[x] = static_cast<quint16>(std::lround((raw[y * outW + x] - minimum) * 65535.0f /
                                                     (maximum - minimum)));
    }
    return guide;
}
}
