#include "rendering/processor.h"

#include <QColorSpace>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QImageWriter>
#include <QSaveFile>
#include <QThread>
#include <d3dcompiler.h>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <array>
#include <vector>

namespace tp {
namespace {
constexpr auto rgba = DXGI_FORMAT_R8G8B8A8_UNORM;
constexpr auto modelColor = DXGI_FORMAT_R16G16B16A16_FLOAT;
constexpr auto uavFlag = D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

class ComputePass {
public:
    explicit ComputePass(GPUContext &gpu) : gpu_(gpu)
    {
        QFile file(":/shaders/pipeline.hlsl");
        if (!file.open(QIODevice::ReadOnly))
            fail("Cannot open the embedded HLSL compute shader");
        const QByteArray shader = file.readAll();
        ComPtr<ID3DBlob> bytecode, diagnostics;
        const auto compiled = D3DCompile(shader.data(), shader.size(), "pipeline.hlsl", nullptr, nullptr,
                                         "main", "cs_5_1", D3DCOMPILE_ENABLE_STRICTNESS, 0,
                                         &bytecode, &diagnostics);
        if (FAILED(compiled) && diagnostics)
            fail(QString::fromLocal8Bit(static_cast<const char *>(diagnostics->GetBufferPointer()),
                                        diagnostics->GetBufferSize()));
        check(compiled, "D3DCompile");
        D3D12_DESCRIPTOR_RANGE ranges[2]{};
        ranges[0] = {D3D12_DESCRIPTOR_RANGE_TYPE_SRV, 2, 0, 0, 0};
        ranges[1] = {D3D12_DESCRIPTOR_RANGE_TYPE_UAV, 1, 0, 0, 2};
        D3D12_ROOT_PARAMETER parameters[2]{};
        parameters[0].ParameterType = D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        parameters[0].DescriptorTable = {2, ranges};
        parameters[1].ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
        parameters[1].Constants = {0, 0, 8};
        D3D12_ROOT_SIGNATURE_DESC signature{};
        signature.NumParameters = 2;
        signature.pParameters = parameters;
        ComPtr<ID3DBlob> signatureBlob;
        check(D3D12SerializeRootSignature(&signature, D3D_ROOT_SIGNATURE_VERSION_1, &signatureBlob, nullptr),
              "Serialize compute root signature");
        auto *device = gpu.device();
        check(device->CreateRootSignature(0, signatureBlob->GetBufferPointer(), signatureBlob->GetBufferSize(),
                                          IID_PPV_ARGS(&root_)), "Create compute root signature");
        D3D12_COMPUTE_PIPELINE_STATE_DESC pipeline{};
        pipeline.pRootSignature = root_.Get();
        pipeline.CS = {bytecode->GetBufferPointer(), bytecode->GetBufferSize()};
        check(device->CreateComputePipelineState(&pipeline, IID_PPV_ARGS(&pipeline_)), "Create compute pipeline");
        D3D12_DESCRIPTOR_HEAP_DESC heap{};
        heap.Type = D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV;
        heap.NumDescriptors = 3;
        heap.Flags = D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE;
        check(device->CreateDescriptorHeap(&heap, IID_PPV_ARGS(&heap_)), "Create descriptor heap");
    }

    void record(ID3D12Resource *source, ID3D12Resource *other, ID3D12Resource *target, unsigned mode, int opacity,
                const NeuralOptions &options = {})
    {
        const auto dest = target->GetDesc();
        auto *device = gpu_.device();
        auto handle = heap_->GetCPUDescriptorHandleForHeapStart();
        const UINT step = device->GetDescriptorHandleIncrementSize(D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV);
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
        srv.Shader4ComponentMapping = D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.ViewDimension = D3D12_SRV_DIMENSION_TEXTURE2D;
        srv.Texture2D.MipLevels = 1;
        srv.Format = source ? source->GetDesc().Format : rgba;
        device->CreateShaderResourceView(source, &srv, handle);
        handle.ptr += step;
        srv.Format = other ? other->GetDesc().Format : rgba;
        device->CreateShaderResourceView(other, &srv, handle);
        handle.ptr += step;
        device->CreateUnorderedAccessView(target, nullptr, nullptr, handle);

        auto *list = gpu_.commands();
        ID3D12DescriptorHeap *heaps[] = {heap_.Get()};
        list->SetDescriptorHeaps(1, heaps);
        list->SetComputeRootSignature(root_.Get());
        list->SetPipelineState(pipeline_.Get());
        list->SetComputeRootDescriptorTable(0, heap_->GetGPUDescriptorHandleForHeapStart());
        const struct { UINT width, height, mode; float opacity, color, transfer, paperWhite, padding; } constants{
            static_cast<UINT>(dest.Width), dest.Height, mode, opacity / 100.0f,
            options.color, options.transfer, std::max(options.paperWhite, 0.01f), 0.0f
        };
        list->SetComputeRoot32BitConstants(1, 8, &constants, 0);
        list->Dispatch((constants.width + 7) / 8, (constants.height + 7) / 8, 1);
    }
private:
    GPUContext &gpu_;
    ComPtr<ID3D12RootSignature> root_;
    ComPtr<ID3D12PipelineState> pipeline_;
    ComPtr<ID3D12DescriptorHeap> heap_;
};

void checkBudget(const GPUContext &gpu, quint64 bytes)
{
    const auto vram = gpu.memory();
    if (vram.budget && bytes > vram.budget - std::min(vram.usage, vram.budget))
        fail("GPU textures exceed current DXGI local-memory budget. Reduce output resolution.");
}

QImage downloadedImage(ID3D12Resource *readback, D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout, QSize size)
{
    QImage output(size, QImage::Format_RGBA8888);
    if (output.isNull())
        fail("Cannot allocate memory for the exported image");
    void *data = nullptr;
    const D3D12_RANGE read{0, readback->GetDesc().Width};
    check(readback->Map(0, &read, &data), "Map output pixels");
    for (int y = 0; y < size.height(); ++y)
        std::memcpy(output.scanLine(y), static_cast<const uchar *>(data) + layout.Offset +
                    quint64(y) * layout.Footprint.RowPitch, size.width() * 4ull);
    const D3D12_RANGE written{0, 0};
    readback->Unmap(0, &written);
    output.setColorSpace(QColorSpace::SRgb);
    return output;
}

void verifyWrite(ID3D12Resource *readback, D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout, QSize size)
{
    void *data = nullptr;
    const D3D12_RANGE read{0, readback->GetDesc().Width};
    check(readback->Map(0, &read, &data), "Map NR verification texture");
    quint64 invalid = 0;
    for (int y = 0; y < size.height(); ++y) {
        const auto *row = reinterpret_cast<const quint16 *>(static_cast<const uchar *>(data)
                        + layout.Offset + quint64(y) * layout.Footprint.RowPitch);
        for (int x = 0; x < size.width(); ++x) {
            const auto *rgb = row + x * 4;
            for (int c = 0; c < 3; ++c)
                invalid += rgb[c] == 0xc800 || (rgb[c] & 0x7c00) == 0x7c00;
        }
    }
    const D3D12_RANGE written{0, 0};
    readback->Unmap(0, &written);
    if (invalid)
        fail(QStringLiteral("Feature 18 left %1 unwritten or non-finite RGB channels").arg(invalid));
    qInfo("Feature 18 RGB texture fully written and finite after GPU fence");
}

QImage composeTextures(GPUContext &gpu, ComputePass &pass, ID3D12Resource *a, ID3D12Resource *b,
                       QSize size, int opacity, unsigned mode, const NeuralOptions &options = {})
{
    auto output = gpu.image(size, rgba, unordered, uavFlag);
    gpu.begin();
    pass.record(a, b, output.Get(), mode, opacity, options);
    gpu.transition(output.Get(), unordered, D3D12_RESOURCE_STATE_COPY_SOURCE);
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout{};
    auto staging = gpu.readback(output.Get(), layout);
    gpu.submit();
    return downloadedImage(staging.Get(), layout, size);
}
}

QImage normalizeImage(QImage image)
{
    if (image.isNull() || image.width() > 16384 || image.height() > 16384)
        fail("Invalid image or dimensions exceed the D3D12 limit");
    if (image.colorSpace().isValid() && image.colorSpace() != QColorSpace(QColorSpace::SRgb))
        image.convertToColorSpace(QColorSpace::SRgb);
    image = image.convertToFormat(QImage::Format_RGBA8888);
    if (image.isNull())
        fail("Cannot convert image to RGBA");
    image.setColorSpace(QColorSpace::SRgb);
    return image;
}

QImage readImage(const QString &path)
{
    QImageReader reader(path);
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true);
    const QByteArray format = reader.format().toLower();
    if (format != "jpeg" && format != "jpg" && format != "png" && format != "webp") {
        const auto suffix = QFileInfo(path).suffix().toLower();
        if ((suffix == "webp" || suffix == "web") && !QImageReader::supportedImageFormats().contains("webp"))
            fail("WebP decoding requires the Qt Image Formats WebP plugin");
        fail("Expected a readable PNG, JPEG or WebP file");
    }
    const QSize size = reader.size();
    if (size.width() > 16384 || size.height() > 16384)
        fail("Input dimensions exceed the D3D12 texture limit (16384 per side)");
    const QImage decoded = reader.read();
    if (decoded.isNull())
        fail(reader.errorString());
    return normalizeImage(decoded);
}

QString outputImageSuffix(const QString &path)
{
    const auto suffix = QFileInfo(path).suffix().toLower();
    if (suffix != "png" && suffix != "jpg" && suffix != "jpeg" && suffix != "webp")
        fail("Output filename must end in .png, .jpg, .jpeg, or .webp");
    return suffix;
}

void writeImage(const QImage &image, const QString &path)
{
    const auto suffix = outputImageSuffix(path);
    if (suffix == "webp") {
        if (!QImageWriter::supportedImageFormats().contains("webp"))
            fail("WebP encoding requires the Qt Image Formats WebP plugin");
        if (image.width() > 16383 || image.height() > 16383)
            fail("WebP output dimensions must not exceed 16383 pixels per side");
    }
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        fail(file.errorString());
    QImageWriter writer(&file, suffix.toLatin1());
    if (suffix == "webp")
        writer.setQuality(100);
    else if (suffix == "jpg" || suffix == "jpeg")
        writer.setQuality(95);
    if (!writer.write(image))
        fail(writer.errorString());
    if (!file.commit())
        fail(file.errorString());
}

QSize outputSize(QSize size, int factor)
{
    constexpr std::array allowed{1, 2, 3, 4, 6, 8};
    if (std::find(allowed.begin(), allowed.end(), factor) == allowed.end())
        fail("Scale must be 1, 2, 3, 4, 6, or 8");
    if (size.isEmpty() || size.width() > 16384 / factor || size.height() > 16384 / factor)
        fail("Output dimensions exceed the D3D12 texture limit (16384 per side)");
    return size * factor;
}

void reportGPU(const GPUContext &gpu)
{
    const auto vram = gpu.memory();
    qInfo().noquote() << "GPU:" << gpu.adapterName() << "| Windows driver:" << gpu.driverVersion();
    qInfo("VRAM (process resident / local budget / dedicated): %llu / %llu / %llu MiB",
          vram.usage >> 20, vram.budget >> 20, vram.dedicated >> 20);
}

QImage renderNeural(GPUContext &gpu, const QImage &input, const QImage &depth,
                    const QString &runtime, const NeuralOptions &options, int opacity, QSize output,
                    RuntimeMode mode, QImage *depthPreview)
{
    const auto size = input.size();
    if (options.layers < 1 || options.layers > 8)
        fail("Neural Rendering layers must be in 1..8");
    if (output.isEmpty())
        output = size;
    checkBudget(gpu, quint64(size.width()) * size.height() * 36 + quint64(output.width()) * output.height() * 4);
    DLSSRuntime nr(gpu, runtime, mode);
    nr.create(size, options);
    ComputePass pass(gpu);
    auto source = gpu.image(size, rgba, D3D12_RESOURCE_STATE_COPY_DEST);
    auto color = gpu.image(size, modelColor, unordered, uavFlag);
    auto result = gpu.image(size, modelColor, unordered, uavFlag);
    auto z = gpu.image(size, DXGI_FORMAT_R32_FLOAT, D3D12_RESOURCE_STATE_COPY_DEST);
    auto motion = gpu.image(size, DXGI_FORMAT_R16G16_FLOAT, D3D12_RESOURCE_STATE_COPY_DEST);

    std::vector<float> depthPixels(static_cast<size_t>(size.width()) * size.height(), 0.5f);
    if (!depth.isNull()) {
        const auto gray = depth.convertToFormat(QImage::Format_Grayscale16).scaled(size, Qt::IgnoreAspectRatio,
                                                                                   Qt::SmoothTransformation);
        if (gray.isNull())
            fail("Cannot allocate the depth guide");
        if (depthPreview)
            *depthPreview = gray;
        for (int y = 0; y < size.height(); ++y) {
            const auto *row = reinterpret_cast<const quint16 *>(gray.constScanLine(y));
            for (int x = 0; x < size.width(); ++x)
                depthPixels[static_cast<size_t>(y) * size.width() + x] = row[x] / 65535.0f;
        }
    } else {
        qInfo("Depth guide: constant reversed-Z diagnostic plane");
        if (depthPreview) {
            *depthPreview = QImage(1, 1, QImage::Format_Grayscale16);
            if (!depthPreview->isNull())
                *reinterpret_cast<quint16 *>(depthPreview->scanLine(0)) = 32768;
        }
    }
    gpu.begin();
    auto sourceUpload = gpu.upload(source.Get(), input.constBits(), input.bytesPerLine(), shaderRead);
    auto depthUpload = gpu.upload(z.Get(), depthPixels.data(), size.width() * sizeof(float), shaderRead);
    auto mvUpload = gpu.upload(motion.Get(), nullptr, 0, shaderRead);
    pass.record(source.Get(), nullptr, color.Get(), 0, 0, options);
    gpu.transition(color.Get(), unordered, shaderRead);
    gpu.submit();
    sourceUpload.Reset();
    depthUpload.Reset();
    mvUpload.Reset();
    std::vector<float>().swap(depthPixels);

    const auto runFrame = [&](bool reset) {
        if (QThread::currentThread()->isInterruptionRequested())
            fail("Cancelled");
        gpu.begin();
        pass.record(nullptr, nullptr, result.Get(), 1, 0);
        gpu.uavBarrier(result.Get());
        nr.evaluate(color.Get(), z.Get(), motion.Get(), result.Get(), reset);
        gpu.uavBarrier(result.Get());
        gpu.submit();
    };
    const auto logFrame = [&](int layer, int frame) {
        qInfo("NR frame %d/%d (layer %d/%d, GPU fence succeeded)",
              layer * options.frames + frame + 1, options.layers * options.frames,
              layer + 1, options.layers);
    };
    for (int layer = 0; layer < options.layers; ++layer) {
        for (int frame = 0; frame < options.frames; ++frame) {
            runFrame(frame == 0);
            logFrame(layer, frame);
        }

        gpu.begin();
        constexpr auto copySource = D3D12_RESOURCE_STATE_COPY_SOURCE;
        gpu.transition(result.Get(), unordered, copySource);
        D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout{};
        auto staging = gpu.readback(result.Get(), layout);
        gpu.transition(result.Get(), copySource, shaderRead);
        if (layer + 1 < options.layers) {
            // Keep the original preview/opacity source intact. Feed the finished
            // layer back through the model's FP16 input at the same resolution.
            gpu.transition(color.Get(), shaderRead, unordered);
            pass.record(result.Get(), nullptr, color.Get(), 6, 0);
            gpu.transition(color.Get(), unordered, shaderRead);
            gpu.transition(result.Get(), shaderRead, unordered);
        }
        gpu.submit();
        verifyWrite(staging.Get(), layout, size);
    }
    reportGPU(gpu);
    return composeTextures(gpu, pass, source.Get(), result.Get(), output, opacity, 2, options);
}

QImage composite(GPUContext &gpu, const QImage &source, const QImage &neural, QSize output, int opacity)
{
    checkBudget(gpu, quint64(output.width()) * output.height() * 4
                   + quint64(source.width()) * source.height() * 4 + quint64(neural.width()) * neural.height() * 4);
    ComputePass pass(gpu);
    auto a = gpu.image(source.size(), rgba, D3D12_RESOURCE_STATE_COPY_DEST);
    auto b = gpu.image(neural.size(), rgba, D3D12_RESOURCE_STATE_COPY_DEST);
    gpu.begin();
    auto uploadA = gpu.upload(a.Get(), source.constBits(), source.bytesPerLine(), shaderRead);
    auto uploadB = gpu.upload(b.Get(), neural.constBits(), neural.bytesPerLine(), shaderRead);
    gpu.submit();
    return composeTextures(gpu, pass, a.Get(), b.Get(), output, opacity, 3);
}

void compositorSelfTest(GPUContext &gpu)
{
    QImage a(1, 1, QImage::Format_RGBA8888);
    QImage b(1, 1, QImage::Format_RGBA8888);
    a.fill(QColor(0, 0, 0, 128));
    b.fill(Qt::white);
    for (const auto &[opacity, expected] : {std::pair{0, 0}, {50, 188}, {100, 255}}) {
        const auto image = composite(gpu, a, b, QSize(8, 8), opacity);
        const auto pixel = image.pixelColor(7, 7);
        if (image.size() != QSize(8, 8) || std::abs(pixel.red() - expected) > 1 || pixel.alpha() != 128)
            fail(QStringLiteral("GPU linear-light opacity test failed at %1%").arg(opacity));
    }
    qInfo("GPU compositor: 0/50/100%%, linear midpoint, alpha and 8x output passed");
}
}
