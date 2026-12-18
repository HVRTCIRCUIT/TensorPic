#include "dlss/ngx.h"

#include <QDir>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QDebug>
#include <QRegularExpression>
#include <vector>
#include "dlss/ngx_abi.h"
#include "dlss/nr_calls.h"

namespace tp {
namespace {
QString loadedPath(HMODULE module)
{
    if (!module)
        return {};
    std::wstring path(32768, L'\0');
    const DWORD length = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
    return length && length < path.size() ? QString::fromWCharArray(path.data(), length) : QString();
}

QString driverCorePath()
{
    DWORD bytes = 0;
    const auto key = L"SYSTEM\\CurrentControlSet\\Services\\nvlddmkm\\NGXCore";
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, L"NGXPath", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ,
                     nullptr, nullptr, &bytes) == ERROR_SUCCESS && bytes >= sizeof(wchar_t)) {
        std::wstring directory(bytes / sizeof(wchar_t), L'\0');
        if (RegGetValueW(HKEY_LOCAL_MACHINE, key, L"NGXPath", RRF_RT_REG_SZ | RRF_RT_REG_EXPAND_SZ,
                         nullptr, directory.data(), &bytes) == ERROR_SUCCESS) {
            const auto path = QDir(QString::fromWCharArray(directory.c_str())).filePath("_nvngx.dll");
            if (QFileInfo(path).isFile())
                return QDir::toNativeSeparators(path);
        }
    }
    fail("Installed NVIDIA NGX driver core (_nvngx.dll) was not found through NGXPath");
}

void requireResult(unsigned result, const QString &operation)
{
    qInfo().noquote() << operation + ":" << hexCode(result);
    if (result == 1)
        return;
    QString detail;
    switch (result) {
    case 0xbad00001: detail = " (feature unsupported by this GPU/runtime)"; break;
    case 0xbad00002: detail = " (runtime rejected the host platform or initialization context)"; break;
    case 0xbad00004: detail = " (feature missing from the NGX registry)"; break;
    case 0xbad00005: detail = " (invalid parameters or incompatible runtime ABI)"; break;
    case 0xbad00007: detail = " (NGX has not been initialized)"; break;
    case 0xbad0000b: detail = " (feature initialization failed)"; break;
    case 0xbad0000c: detail = " (driver/runtime out of date)"; break;
    case 0xbad0000d: detail = " (out of GPU memory)"; break;
    default: break;
    }
    fail(QStringLiteral("%1 failed with %2%3").arg(operation, hexCode(result), detail));
}

void ngxLog(const char *message, int, int)
{
    qInfo().noquote() << "NGX:" << QString::fromLocal8Bit(message).trimmed();
}
}

QString fileVersion(const QString &path)
{
    const auto wide = QDir::toNativeSeparators(path).toStdWString();
    DWORD unused = 0;
    const DWORD bytes = GetFileVersionInfoSizeW(wide.c_str(), &unused);
    if (bytes) {
        std::vector<char> storage(bytes);
        void *data = nullptr;
        UINT count = 0;
        if (GetFileVersionInfoW(wide.c_str(), 0, bytes, storage.data()) &&
            VerQueryValueW(storage.data(), L"\\", &data, &count) && count >= sizeof(VS_FIXEDFILEINFO)) {
            const auto *v = static_cast<const VS_FIXEDFILEINFO *>(data);
            return QStringLiteral("%1.%2.%3.%4").arg(HIWORD(v->dwFileVersionMS)).arg(LOWORD(v->dwFileVersionMS))
                .arg(HIWORD(v->dwFileVersionLS)).arg(LOWORD(v->dwFileVersionLS));
        }
    }
    return QStringLiteral("unknown");
}

struct DLSSRuntime::State {
    explicit State(GPUContext &context) : gpu(context) {}
    ~State()
    {
        if (feature && release) {
            const auto code = snippet ? tpNrRelease(release, feature) : release(feature);
            qInfo().noquote() << "ReleaseFeature:" << hexCode(code);
        }
        if (parameters) {
            qInfo("Destroying NGX capability parameters");
            qInfo().noquote() << "DestroyParameters:" << hexCode(destroy(parameters));
        }
        if (snippetInitialized)
            qInfo().noquote() << "NR Shutdown:" << hexCode(tpNrShutdown(snippetShutdown, gpu.device()));
        // The direct snippet uses the driver's global services. The driver
        // shutdown entry point faults after an NR session on the tested SDK.
        // Keep the installed core resident and reuse the same D3D12 device.
        if (initialized && !direct) {
            qInfo("Shutting down NGX driver context");
            qInfo().noquote() << "Driver Shutdown:" << hexCode(shutdown(gpu.device()));
        }
        if (snippet)
            FreeLibrary(snippet);
        if (module)
            FreeLibrary(module);
    }
    template<class Function> Function resolve(const char *name, HMODULE owner = nullptr)
    {
        const auto address = GetProcAddress(owner ? owner : module, name);
        if (!address)
            fail(QStringLiteral("Missing %1 export %2")
                 .arg(owner ? QStringLiteral("NR snippet") : QStringLiteral("NGX driver"), QString::fromLatin1(name)));
        return reinterpret_cast<Function>(address);
    }
    GPUContext &gpu;
    HMODULE module = nullptr;
    HMODULE snippet = nullptr;
    NgxParameters *parameters = nullptr;
    NgxHandle *feature = nullptr;
    bool initialized = false;
    bool direct = false;
    bool snippetInitialized = false;
    QString expectedPath;
    std::wstring runtimeDirectory, logDirectory;
    const wchar_t *runtimePaths[1]{};
    NgxCommonInfo common{};
    QTemporaryDir sessionData;
    QSize size;
    NgxDestroy destroy = nullptr;
    NgxCreate create = nullptr;
    NgxEvaluate evaluate = nullptr;
    NgxRelease release = nullptr;
    NgxShutdown shutdown = nullptr;
    NgxShutdown snippetShutdown = nullptr;
    NeuralOptions options;
    int floatSlot = -1;

    void setFloat(const char *name, float value) const
    {
        using Setter = void (*)(NgxParameters *, const char *, float);
        const auto table = *reinterpret_cast<void ***>(parameters);
        reinterpret_cast<Setter>(table[floatSlot])(parameters, name, value);
    }

    void setResource(const char *name, ID3D12Resource *resource) const
    {
        using Setter = void (*)(NgxParameters *, const char *, unsigned long long);
        const auto table = *reinterpret_cast<void ***>(parameters);
        reinterpret_cast<Setter>(table[0])(parameters, name, reinterpret_cast<unsigned long long>(resource));
    }

    void findFloatSetter()
    {
        for (const int slot : {6, 1}) {
            floatSlot = slot;
            setFloat("DLSSNR.TensorPic.FloatProbe", 0.375f);
            float actual = 0;
            if (parameters->Get("DLSSNR.TensorPic.FloatProbe", &actual) == 1 && actual == 0.375f) {
                qInfo("NGX float setter verified at slot %d", slot);
                return;
            }
        }
        fail("Could not verify the NGX float parameter ABI");
    }

    void setTuning() const
    {
        setFloat("DLSSNR.Intensity", options.intensity);
        setFloat("DLSSNR.LocalStructureStrength", options.structure);
        setFloat("DLSSNR.LocalToneStrength", options.tone);
        setFloat("DLSSNR.SkinStructureStrength", options.skin);
        parameters->Set("DLSSNR.Style", options.style);
        parameters->Set("DLSSNR.UseAutoMask", options.autoMask ? 1u : 0u);
        setFloat("DLSSNR.ScalingRatio", 1.0f);
    }
};

DLSSRuntime::DLSSRuntime(GPUContext &gpu, const QString &directory, RuntimeMode mode)
    : state_(std::make_unique<State>(gpu))
{
    init(directory, mode);
}

void DLSSRuntime::init(const QString &directory, RuntimeMode mode)
{
    auto &s = *state_;
    auto &gpu = s.gpu;
    if (directory.isEmpty())
        fail("Choose the folder containing nvngx_dlssnr.dll");
    const QFileInfo selection(directory);
    const QDir folder(selection.isFile() ? selection.absolutePath() : selection.absoluteFilePath());
    const bool direct = mode == RuntimeMode::Direct;
    s.direct = direct;
    const auto original = folder.filePath("nvngx_dlssnr.dllrtx50xx");
    const bool useOriginal = direct && QRegularExpression("RTX 50[0-9]{2}", QRegularExpression::CaseInsensitiveOption)
                                         .match(gpu.adapterName()).hasMatch() && QFileInfo(original).isFile();
    s.expectedPath = QFileInfo(selection.isFile() ? selection.absoluteFilePath() :
                               useOriginal ? original : folder.filePath("nvngx_dlssnr.dll")).canonicalFilePath();
    if (s.expectedPath.isEmpty())
        fail("nvngx_dlssnr.dll is missing from the selected runtime directory");
    qInfo("NR backend: %s", direct ? "direct D3D12 snippet" : "driver NGX");
    qInfo().noquote() << "NR runtime candidate:" << s.expectedPath << "version" << fileVersion(s.expectedPath);
    for (const auto *name : {"nvngx_dlss.dll", "sl.interposer.dll", "sl.dlss_nr.dll"}) {
        const QString path = folder.filePath(QString::fromLatin1(name));
        if (QFileInfo(path).isFile())
            qInfo().noquote() << name << fileVersion(path) << "(companion file)";
    }
    const QString core = driverCorePath();
    qInfo().noquote() << "Driver NGX core:" << core << "version" << fileVersion(core);
    s.module = LoadLibraryExW(core.toStdWString().c_str(), nullptr,
                             LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!s.module)
        fail(QStringLiteral("LoadLibraryExW(_nvngx.dll) failed with Windows error %1").arg(GetLastError()));
    if (direct) {
        HMODULE pinned = nullptr;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                                reinterpret_cast<LPCWSTR>(s.module), &pinned))
            fail("Cannot retain the NGX driver core for the lifetime of the process");
    }

    const auto init = s.resolve<NgxInit>("NVSDK_NGX_D3D12_Init_ProjectID");
    const auto capabilities = s.resolve<NgxCapabilities>("NVSDK_NGX_D3D12_GetCapabilityParameters");
    s.destroy = s.resolve<NgxDestroy>("NVSDK_NGX_D3D12_DestroyParameters");
    s.shutdown = s.resolve<NgxShutdown>("NVSDK_NGX_D3D12_Shutdown1");

    if (!s.sessionData.isValid())
        fail("Cannot create writable NGX session directory");
    s.logDirectory = QDir::toNativeSeparators(s.sessionData.path()).toStdWString();
    s.runtimeDirectory = QDir::toNativeSeparators(folder.absolutePath()).toStdWString();
    s.runtimePaths[0] = s.runtimeDirectory.c_str();
    s.common = {{direct ? nullptr : s.runtimePaths, direct ? 0u : 1u}, nullptr, {ngxLog, 1, true}};
    requireResult(init("a42aa82c-5def-4e22-a5c7-e8878c24444b", 0, "0.1",
                       s.logDirectory.c_str(), gpu.device(), 0x15, &s.common),
                  QStringLiteral("NGX initialization"));
    s.initialized = true;
    qInfo("NGX initialization succeeded");
    requireResult(capabilities(&s.parameters), QStringLiteral("NGX capability parameters"));
    if (!s.parameters)
        fail("NGX returned a null capability parameter map");

    if (direct) {
        const auto path = QDir::toNativeSeparators(s.expectedPath).toStdWString();
        s.snippet = LoadLibraryExW(path.c_str(), nullptr,
                                  LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!s.snippet)
            fail(QStringLiteral("LoadLibraryExW(nvngx_dlssnr.dll) failed with Windows error %1").arg(GetLastError()));
        const QString selected = QFileInfo(loadedPath(s.snippet)).canonicalFilePath();
        if (selected.isEmpty() || selected.compare(s.expectedPath, Qt::CaseInsensitive) != 0)
            fail("Windows did not load the selected NR snippet");
        qInfo().noquote() << "Direct NR snippet loaded:" << selected;
        const auto snippetInit = s.resolve<NgxSnippetInit>("NVSDK_NGX_D3D12_Init_Ext", s.snippet);
        s.snippetShutdown = s.resolve<NgxShutdown>("NVSDK_NGX_D3D12_Shutdown1", s.snippet);
        constexpr unsigned long long tensorPicApplicationId = 0xa42aa82c;
        const unsigned result = tpNrInit(snippetInit, tensorPicApplicationId, s.logDirectory.c_str(),
                                        gpu.device(), 0x15, s.parameters);
        requireResult(result, QStringLiteral("Direct NR snippet Init_Ext"));
        s.snippetInitialized = true;
    }
    s.create = s.resolve<NgxCreate>("NVSDK_NGX_D3D12_CreateFeature", s.snippet);
    s.evaluate = s.resolve<NgxEvaluate>("NVSDK_NGX_D3D12_EvaluateFeature", s.snippet);
    s.release = s.resolve<NgxRelease>("NVSDK_NGX_D3D12_ReleaseFeature", s.snippet);
    s.findFloatSetter();
}

DLSSRuntime::~DLSSRuntime() = default;

void DLSSRuntime::create(QSize size, const NeuralOptions &options)
{
    auto &s = *state_;
    s.size = size;
    s.options = options;
    auto *p = s.parameters;
    p->Set("CreationNodeMask", 1u);
    p->Set("VisibilityNodeMask", 1u);
    p->Set("DLSSNR.Enabled", 1u);
    p->Set("DLSSNR.Width", static_cast<unsigned>(size.width()));
    p->Set("DLSSNR.Height", static_cast<unsigned>(size.height()));
    p->Set("DLSSNR.Hint.Render.Preset", 0u);
    p->Set("DLSSNR.UICorrection", 0u);
    s.setTuning();
    s.gpu.begin();
    const unsigned result = s.snippet ? tpNrCreate(s.create, s.gpu.commands(), p, &s.feature) :
                                       s.create(s.gpu.commands(), 18, p, &s.feature);
    requireResult(result, QStringLiteral("DLSS Neural Rendering CreateFeature(18)"));
    if (!s.feature)
        fail("DLSS Neural Rendering returned a null feature 18 handle");
    s.gpu.submit();

    const QString loaded = loadedPath(s.snippet ? s.snippet : GetModuleHandleW(L"nvngx_dlssnr.dll"));
    const QString canonical = QFileInfo(loaded).canonicalFilePath();
    qInfo().noquote() << "NR runtime actually loaded:" << (canonical.isEmpty() ? QStringLiteral("unresolved") : canonical);
    if (canonical.isEmpty() || canonical.compare(s.expectedPath, Qt::CaseInsensitive) != 0)
        fail("NGX did not load the selected nvngx_dlssnr.dll; result cannot be attributed to this runtime");
}

void DLSSRuntime::evaluate(ID3D12Resource *color, ID3D12Resource *depth, ID3D12Resource *motion,
                          ID3D12Resource *output, bool reset)
{
    auto &s = *state_;
    auto *p = s.parameters;
    if (!s.feature || !color || !depth || !motion || !output || color == output)
        fail("Invalid feature 18 handle or input/output resource");
    for (const auto &[resource, role] : {std::pair{color, "Color"}, {depth, "Depth"}, {motion, "Motion"}, {output, "Output"}}) {
        const auto desc = resource->GetDesc();
        if (desc.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || desc.Width != unsigned(s.size.width()) ||
            desc.Height != unsigned(s.size.height()) || desc.SampleDesc.Count != 1)
            fail(QStringLiteral("Invalid DLSSNR resource dimensions: %1").arg(QString::fromLatin1(role)));
        s.gpu.assertState(resource, resource == output ? unordered : shaderRead, role);
    }
    if (color->GetDesc().Format != DXGI_FORMAT_R16G16B16A16_FLOAT ||
        output->GetDesc().Format != DXGI_FORMAT_R16G16B16A16_FLOAT ||
        depth->GetDesc().Format != DXGI_FORMAT_R32_FLOAT || motion->GetDesc().Format != DXGI_FORMAT_R16G16_FLOAT ||
        !(output->GetDesc().Flags & D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS))
        fail("Invalid DLSSNR resource formats or missing output UAV capability");
    qInfo("NR resource barriers verified: Color/Depth/MVec=SRV, Output=UAV");
    s.setResource("DLSSNR.Color", color);
    s.setResource("DLSSNR.Depth", depth);
    s.setResource("DLSSNR.MVec", motion);
    s.setResource("DLSSNR.Output", output);
    s.setTuning();
    p->Set("DLSSNR.DepthInverted", 1u);
    p->Set("DLSSNR.Reset", reset ? 1u : 0u);
    s.setFloat("DLSSNR.MVecScaleX", 1.0f);
    s.setFloat("DLSSNR.MVecScaleY", 1.0f);
    for (const char *region : {"Color", "Output", "Depth", "MVec"}) {
        const QByteArray base = QByteArray("DLSSNR.") + region + "Subrect";
        p->Set((base + "BaseX").constData(), 0u);
        p->Set((base + "BaseY").constData(), 0u);
        p->Set((base + "Width").constData(), static_cast<unsigned>(s.size.width()));
        p->Set((base + "Height").constData(), static_cast<unsigned>(s.size.height()));
    }
    requireResult(s.snippet ? tpNrEvaluate(s.evaluate, s.gpu.commands(), s.feature, p) :
                              s.evaluate(s.gpu.commands(), s.feature, p, nullptr),
                  QStringLiteral("DLSS Neural Rendering EvaluateFeature(18)"));
}
}
