#include "rendering/processor.h"
#include "application/commands.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QThread>
#include <cmath>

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
    parser.addPositionalArgument("command", "info | probe | render | composite | self-test");
    parser.addOptions({
        {{"r", "runtime"}, "Folder or file for the local NR runtime.", "path"},
        {"direct-snippet", "Call the selected NR DLL directly through its experimental D3D12 ABI."},
        {"driver-ngx", "Use the driver's standard NGX dispatcher for diagnostics."},
        {"repeat", "Repeat the NR probe in the same process.", "count", "1"},
        {{"i", "input"}, "Input PNG, JPEG or WebP.", "filename"},
        {{"o", "output"}, "Output PNG, JPEG or WebP.", "filename"},
        {"neural", "Verified NR output from a previous render for compositing.", "filename"},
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
                const auto result = tp::renderNeural(gpu, input, parser.value("runtime"), opts, 100, {}, mode);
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
        if (command != "render" && command != "composite")
            tp::fail("Unknown command");
        if (parser.value("input").isEmpty() || parser.value("output").isEmpty())
            tp::fail("--input and --output are required");
        auto input = tp::readImage(parser.value("input"));
        if (parser.isSet("preview") && (input.width() > 960 || input.height() > 960))
            input = input.scaled(960, 960, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        const int scale = number(parser, "scale", 1, 8);
        const int opacity = number(parser, "opacity", 0, 100);
        const auto size = tp::outputSize(input.size(), scale);
        QImage output;
        if (command == "render") {
            const auto opts = readNeuralOptions(parser);
            output = tp::renderNeural(gpu, input, parser.value("runtime"), opts, opacity, size, mode);
        } else {
            output = tp::composite(gpu, input, tp::readImage(parser.value("neural")), size, opacity);
        }
        if (QThread::currentThread()->isInterruptionRequested())
            tp::fail("Cancelled");
        tp::writeImage(output, parser.value("output"));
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
