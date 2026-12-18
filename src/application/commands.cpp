#include "rendering/processor.h"
#include "application/commands.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImageReader>
#include <QThread>
#include <cmath>
#ifdef TP_HAS_DEPTH_MODEL
#include "depth/estimator.h"
#endif

namespace {
int number(const QCommandLineParser &parser, const char *key, int from, int to)
{
    bool ok = false;
    const auto n = parser.value(QString::fromLatin1(key)).toInt(&ok);
    if (!ok || n < from || n > to)
        tp::fail(QStringLiteral("Invalid --%1 (expected %2..%3)").arg(QString::fromLatin1(key)).arg(from).arg(to));
    return n;
}

float amount(const QCommandLineParser &parser, const char *key, float minimum = 0, float maximum = 2)
{
    bool ok = false;
    const auto n = parser.value(QString::fromLatin1(key)).toFloat(&ok);
    if (!ok || !std::isfinite(n) || n < minimum || n > maximum)
        tp::fail(QStringLiteral("Invalid --%1 (expected %2..%3)").arg(QString::fromLatin1(key))
                 .arg(minimum).arg(maximum));
    return n;
}

tp::NeuralOptions readNeuralOptions(const QCommandLineParser &parser)
{
    tp::NeuralOptions result;
    result.intensity = amount(parser, "intensity");
    result.structure = amount(parser, "structure");
    result.tone = amount(parser, "tone");
    result.skin = amount(parser, "skin");
    result.color = amount(parser, "color", 0, 1);
    result.transfer = amount(parser, "transfer", 0, 1);
    result.paperWhite = amount(parser, "paper-white", 0, 16);
    result.autoMask = number(parser, "auto-mask", 0, 1) != 0;
    result.style = static_cast<unsigned>(number(parser, "style", 0, 2));
    result.frames = number(parser, "frames", 1, 32);
    result.layers = number(parser, "layers", 1, 8);
    return result;
}

QImage testPattern()
{
    QImage image(512, 512, QImage::Format_RGBA8888);
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const int check = ((x / 40 + y / 52) % 2) * 32;
            image.setPixelColor(x, y, QColor(x / 3 + check, 32 + y / 4, (x + y) / 8 + check));
        }
    }
    return image;
}
}

int tp::runCommand(const QStringList &arguments, std::unique_ptr<GPUContext> &context)
{
    QCommandLineParser parser;
    parser.setApplicationDescription("D3D12 image processor and experimental NGX feature 18 diagnostics");
    parser.addHelpOption();
    parser.addPositionalArgument("command", "info | probe | render | depth | export-depth | composite | self-test");
    parser.addOptions({
        {{"r", "runtime"}, "Folder or file for the local NR runtime.", "path"},
        {"direct-snippet", "Call the selected NR DLL directly through its experimental D3D12 ABI."},
        {"driver-ngx", "Use the driver's standard NGX dispatcher for diagnostics."},
        {"repeat", "Repeat the NR probe in the same process.", "count", "1"},
        {{"i", "input"}, "Input PNG, JPEG or WebP.", "filename"},
        {{"o", "output"}, "Output PNG, JPEG or WebP.", "filename"},
        {"neural", "Verified NR output from a previous render for compositing.", "filename"},
        {"depth", "PNG depth guide, white near and black far.", "filename"},
        {"depth-model", "Depth Anything V2 Small ONNX model for GPU depth estimation.", "filename"},
        {"depth-cache", "Write the generated guide to this PNG before evaluating NR.", "filename"},
        {"depth-preview", "Save the depth guide actually supplied to NR for visualization.", "filename"},
        {"width", "Target depth export width.", "pixels"},
        {"height", "Target depth export height.", "pixels"},
        {"scale", "Output scale factor.", "factor", "1"},
        {"opacity", "Effect opacity in percent.", "percent", "100"},
        {"frames", "Successive temporal NR evaluations.", "count", "4"},
        {"layers", "Apply NR to the previous layer's result, one to eight times.", "count", "1"},
        {"intensity", "NR intensity (experimental).", "strength", "1"},
        {"structure", "NR local structure (experimental).", "strength", "1"},
        {"tone", "NR local tone (experimental).", "strength", "1"},
        {"skin", "NR skin structure (experimental).", "strength", "1"},
        {"style", "NR style: 0 Standard, 1 Natural, 2 Cinematic.", "index", "0"},
        {"color", "Output chroma transfer strength (0..1).", "strength", "1"},
        {"transfer", "Output luminance transfer strength (0..1).", "strength", "1"},
        {"paper-white", "Model input paper-white scale (0..16).", "scale", "1"},
        {"auto-mask", "NR automatic mask: 0 off, 1 on.", "mode", "0"},
        {"preview", "Downsample input to at most 960 pixels on the longer side for testing."}
    });
    if (!parser.parse(arguments)) {
        qCritical().noquote() << "ERROR" << parser.errorText();
        return 2;
    }
    if (parser.isSet("help") || parser.positionalArguments().size() != 1) {
        qInfo().noquote() << parser.helpText();
        return parser.isSet("help") ? 0 : 2;
    }

    const auto command = parser.positionalArguments().first();
    const auto mode = parser.isSet("driver-ngx") ? RuntimeMode::Driver : RuntimeMode::Direct;
    QElapsedTimer elapsed;
    elapsed.start();
    try {
        if (parser.isSet("depth-preview") &&
            (command != "render" || QFileInfo(parser.value("depth-preview")).absoluteFilePath().compare(
                          QFileInfo(parser.value("output")).absoluteFilePath(), Qt::CaseInsensitive) == 0))
            tp::fail("--depth-preview requires a separate render output path");
        if (command == "export-depth") {
            if (parser.value("input").isEmpty() || QFileInfo(parser.value("output")).suffix().compare("png", Qt::CaseInsensitive) != 0)
                tp::fail("Depth export requires an input map and a PNG output filename");
            QImageReader reader(parser.value("input"), "png");
            auto depth = reader.read();
            if (depth.isNull())
                tp::fail(QStringLiteral("Depth PNG: %1").arg(reader.errorString()));
            const QSize size(number(parser, "width", 1, 16384), number(parser, "height", 1, 16384));
            depth = depth.convertToFormat(QImage::Format_Grayscale16)
                         .scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
                         .convertToFormat(QImage::Format_Grayscale16);
            if (depth.isNull())
                tp::fail("Cannot allocate the depth export image");
            if (QThread::currentThread()->isInterruptionRequested())
                tp::fail("Cancelled");
            tp::writeImage(depth, parser.value("output"));
            qInfo("DEPTH_EXPORT_COMPLETE %dx%d (16-bit PNG)", size.width(), size.height());
            return 0;
        }
        if (!context)
            context = std::make_unique<GPUContext>();
        auto &gpu = *context;
        gpu.resetResourceTracking();
        tp::reportGPU(gpu);
        if (command == "info")
            return 0;
        if (command == "self-test") {
            tp::compositorSelfTest(gpu);
            if (parser.isSet("output"))
                tp::writeImage(testPattern(), parser.value("output"));
            return 0;
        }
        if (command == "probe") {
            auto opts = readNeuralOptions(parser);
            opts.frames = 1;
            const auto input = testPattern();
            const auto repetitions = number(parser, "repeat", 1, 16);
            for (int iteration = 0; iteration < repetitions; ++iteration) {
                gpu.resetResourceTracking();
                const auto result = tp::renderNeural(gpu, input, {}, parser.value("runtime"), opts, 100, {}, mode);
                quint64 delta = 0;
                for (int y = 0; y < input.height(); ++y) {
                    const auto *before = input.constScanLine(y);
                    const auto *after = result.constScanLine(y);
                    for (int x = 0; x < input.width(); ++x)
                        for (int c = 0; c < 3; ++c)
                            delta += std::abs(before[x * 4 + c] - after[x * 4 + c]);
                }
                qInfo("Probe mean absolute RGB delta (8-bit): %.4f", delta / (3.0 * input.width() * input.height()));
                if (!delta)
                    tp::fail("Feature 18 wrote a texture but the diagnostic pattern remained identical");
            }
            qInfo("NR_VERIFIED feature=18 mode=probe elapsed_ms=%lld", elapsed.elapsed());
            return 0;
        }
        if (command != "render" && command != "composite" && command != "depth")
            tp::fail("Unknown command");
        if (parser.value("input").isEmpty() || parser.value("output").isEmpty())
            tp::fail("--input and --output are required");
        auto input = tp::readImage(parser.value("input"));
        QImage estimatedDepth;
        if (parser.isSet("depth-model")) {
            if (parser.isSet("depth") || command == "composite")
                tp::fail("Choose either an ONNX depth model or a PNG guide for NR");
#ifdef TP_HAS_DEPTH_MODEL
            estimatedDepth = tp::estimateDepth(gpu, input, parser.value("depth-model"));
            if (parser.isSet("depth-cache"))
                tp::writeImage(estimatedDepth, parser.value("depth-cache"));
#else
            tp::fail("This build has no ONNX Runtime DirectML depth support");
#endif
        }
        if (command == "depth") {
            if (estimatedDepth.isNull())
                tp::fail("--depth-model is required for the depth command");
            tp::writeImage(estimatedDepth, parser.value("output"));
            qInfo("DEPTH_COMPLETE elapsed_ms=%lld", elapsed.elapsed());
            return 0;
        }
        if (parser.isSet("preview") && (input.width() > 960 || input.height() > 960))
            input = input.scaled(960, 960, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        const int scale = number(parser, "scale", 1, 8);
        const int opacity = number(parser, "opacity", 0, 100);
        const auto size = tp::outputSize(input.size(), scale);
        QImage output;
        QImage depthPreview;
        if (command == "render") {
            const auto opts = readNeuralOptions(parser);
            QImage depth = std::move(estimatedDepth);
            if (parser.isSet("depth")) {
                QImageReader reader(parser.value("depth"), "png");
                depth = reader.read();
                if (depth.isNull())
                    tp::fail(QStringLiteral("Depth PNG: %1").arg(reader.errorString()));
            }
            const bool saveDepth = parser.isSet("depth-preview");
            const bool saveSourceGuide = saveDepth && parser.isSet("preview") && !depth.isNull();
            output = tp::renderNeural(gpu, input, depth, parser.value("runtime"), opts, opacity, size, mode,
                                      saveDepth && !saveSourceGuide ? &depthPreview : nullptr);
            if (saveSourceGuide)
                depthPreview = depth.convertToFormat(QImage::Format_Grayscale16);
        } else {
            output = tp::composite(gpu, input, tp::readImage(parser.value("neural")), size, opacity);
        }
        if (QThread::currentThread()->isInterruptionRequested())
            tp::fail("Cancelled");
        tp::writeImage(output, parser.value("output"));
        if (command == "render" && parser.isSet("depth-preview")) {
            try {
                tp::writeImage(depthPreview, parser.value("depth-preview"));
            } catch (const std::exception &error) {
                qWarning("Depth preview could not be saved: %s", error.what());
            }
        }
        if (command == "render")
            qInfo("NR_VERIFIED feature=18 mode=render elapsed_ms=%lld", elapsed.elapsed());
        else
            qInfo("COMPOSITE_COMPLETE elapsed_ms=%lld", elapsed.elapsed());
        return 0;
    } catch (const std::exception &error) {
        qCritical("ERROR %s", error.what());
        return 3;
    }
}
