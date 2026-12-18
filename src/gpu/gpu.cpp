#include "gpu/gpu.h"

#include <cstring>
#include <stdexcept>
#include <d3d12sdklayers.h>

namespace tp {
void fail(const QString &message) { throw std::runtime_error(message.toUtf8().constData()); }

QString hexCode(quint32 value) { return QStringLiteral("0x%1").arg(value, 8, 16, QLatin1Char('0')); }

void check(HRESULT result, const char *operation)
{
    if (FAILED(result))
        fail(QStringLiteral("%1 failed (%2)").arg(QString::fromLatin1(operation), hexCode(result)));
}

GPUContext::GPUContext()
{
    ComPtr<IDXGIFactory6> factory;
    check(CreateDXGIFactory2(0, IID_PPV_ARGS(&factory)), "CreateDXGIFactory2");
    for (UINT index = 0; !device_; ++index) {
        ComPtr<IDXGIAdapter1> candidate;
        const HRESULT result = factory->EnumAdapterByGpuPreference(
            index, DXGI_GPU_PREFERENCE_HIGH_PERFORMANCE, IID_PPV_ARGS(&candidate));
        if (result == DXGI_ERROR_NOT_FOUND)
            break;
        check(result, "EnumAdapterByGpuPreference");
        DXGI_ADAPTER_DESC1 description{};
        check(candidate->GetDesc1(&description), "GetDesc1");
        if (description.VendorId != 0x10de || (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE))
            continue;
        if (SUCCEEDED(D3D12CreateDevice(candidate.Get(), D3D_FEATURE_LEVEL_12_0, IID_PPV_ARGS(&device_)))) {
            adapter_ = candidate;
            description_ = description;
            break;
        }
    }
    if (!device_)
        fail("No NVIDIA D3D12 feature level 12_0 adapter found");
    D3D12_COMMAND_QUEUE_DESC desc{};
    desc.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;
    check(device_->CreateCommandQueue(&desc, IID_PPV_ARGS(&queue_)), "CreateCommandQueue");
    check(device_->CreateCommandAllocator(desc.Type, IID_PPV_ARGS(&allocator_)), "CreateCommandAllocator");
    check(device_->CreateCommandList(0, desc.Type, allocator_.Get(), nullptr, IID_PPV_ARGS(&list_)),
          "CreateCommandList");
    check(list_->Close(), "Close initial command list");
    check(device_->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_PPV_ARGS(&fence_)), "CreateFence");
    event_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!event_)
        check(HRESULT_FROM_WIN32(GetLastError()), "CreateEventW");
}

GPUContext::~GPUContext() { CloseHandle(event_); }

QString GPUContext::adapterName() const { return QString::fromWCharArray(description_.Description); }

QString GPUContext::driverVersion() const
{
    LARGE_INTEGER version{};
    if (FAILED(adapter_->CheckInterfaceSupport(__uuidof(IDXGIDevice), &version)))
        return QStringLiteral("unknown");
    const auto value = static_cast<quint64>(version.QuadPart);
    return QStringLiteral("%1.%2.%3.%4").arg(value >> 48).arg((value >> 32) & 65535)
        .arg((value >> 16) & 65535).arg(value & 65535);
}

VideoMemory GPUContext::memory() const
{
    ComPtr<IDXGIAdapter3> adapter;
    DXGI_QUERY_VIDEO_MEMORY_INFO info{};
    if (SUCCEEDED(adapter_.As(&adapter)))
        adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info);
    return {info.CurrentUsage, info.Budget, description_.DedicatedVideoMemory};
}

void GPUContext::begin()
{
    check(device_->GetDeviceRemovedReason(), "D3D12 device");
    if (recording_) {
        check(list_->Close(), "Discard unfinished command list");
        recording_ = false;
    }
    check(allocator_->Reset(), "Reset allocator");
    check(list_->Reset(allocator_.Get(), nullptr), "Reset command list");
    recording_ = true;
}

void GPUContext::submit()
{
    check(list_->Close(), "Close command list");
    recording_ = false;
    ID3D12CommandList *lists[] = {list_.Get()};
    queue_->ExecuteCommandLists(1, lists);
    check(queue_->Signal(fence_.Get(), ++nextFence_), "Signal fence");
    check(fence_->SetEventOnCompletion(nextFence_, event_), "Fence completion event");
    while (WaitForSingleObject(event_, 90000) != WAIT_OBJECT_0) {
        check(device_->GetDeviceRemovedReason(), "D3D12 device while waiting for fence");
        qWarning("D3D12 fence still pending; waiting before releasing GPU resources");
    }
    check(device_->GetDeviceRemovedReason(), "D3D12 device after submission");
}

Texture GPUContext::image(QSize size, DXGI_FORMAT format, D3D12_RESOURCE_STATES state, D3D12_RESOURCE_FLAGS flags)
{
    if (size.isEmpty() || size.width() > 16384 || size.height() > 16384)
        fail("Texture dimensions must be in 1..16384");
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = D3D12_HEAP_TYPE_DEFAULT;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_TEXTURE2D;
    desc.Width = size.width();
    desc.Height = size.height();
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.Format = format;
    desc.SampleDesc.Count = 1;
    desc.Flags = flags;
    Texture texture;
    check(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr,
                                           IID_PPV_ARGS(&texture)), "Allocate GPU texture");
    states_[texture.Get()] = state;
    return texture;
}

Texture GPUContext::buffer(quint64 bytes, D3D12_HEAP_TYPE type, D3D12_RESOURCE_STATES state)
{
    D3D12_HEAP_PROPERTIES heap{};
    heap.Type = type;
    D3D12_RESOURCE_DESC desc{};
    desc.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
    desc.Width = bytes;
    desc.Height = 1;
    desc.DepthOrArraySize = 1;
    desc.MipLevels = 1;
    desc.SampleDesc.Count = 1;
    desc.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    Texture texture;
    check(device_->CreateCommittedResource(&heap, D3D12_HEAP_FLAG_NONE, &desc, state, nullptr,
                                           IID_PPV_ARGS(&texture)), "Allocate staging buffer");
    return texture;
}

Texture GPUContext::upload(ID3D12Resource *image, const void *pixels, qsizetype stride,
                           D3D12_RESOURCE_STATES after)
{
    const auto desc = image->GetDesc();
    D3D12_PLACED_SUBRESOURCE_FOOTPRINT layout{};
    UINT rows = 0;
    UINT64 bytes = 0, rowBytes = 0;
    device_->GetCopyableFootprints(&desc, 0, 1, 0, &layout, &rows, &rowBytes, &bytes);
    if (pixels && (stride < 0 || static_cast<quint64>(stride) < rowBytes))
        fail("Source row is shorter than the GPU texture row");
    Texture staging = buffer(bytes, D3D12_HEAP_TYPE_UPLOAD, D3D12_RESOURCE_STATE_GENERIC_READ);
    void *mapped = nullptr;
    const D3D12_RANGE empty{0, 0};
    check(staging->Map(0, &empty, &mapped), "Map upload buffer");
    auto *dest = static_cast<unsigned char *>(mapped) + layout.Offset;
    for (UINT row = 0; row < rows; ++row) {
        if (pixels)
            std::memcpy(dest, static_cast<const unsigned char *>(pixels) + row * stride, rowBytes);
        else
            std::memset(dest, 0, rowBytes);
        dest += layout.Footprint.RowPitch;
    }
    staging->Unmap(0, nullptr);
    D3D12_TEXTURE_COPY_LOCATION source{}, target{};
    source.pResource = staging.Get();
    source.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    source.PlacedFootprint = layout;
    target.pResource = image;
    list_->CopyTextureRegion(&target, 0, 0, 0, &source, nullptr);
    transition(image, D3D12_RESOURCE_STATE_COPY_DEST, after);
    return staging;
}

Texture GPUContext::readback(ID3D12Resource *image, D3D12_PLACED_SUBRESOURCE_FOOTPRINT &layout)
{
    const auto desc = image->GetDesc();
    UINT64 bytes = 0;
    device_->GetCopyableFootprints(&desc, 0, 1, 0, &layout, nullptr, nullptr, &bytes);
    Texture staging = buffer(bytes, D3D12_HEAP_TYPE_READBACK, D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION source{}, target{};
    source.pResource = image;
    target.pResource = staging.Get();
    target.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    target.PlacedFootprint = layout;
    list_->CopyTextureRegion(&target, 0, 0, 0, &source, nullptr);
    return staging;
}

void GPUContext::assertState(ID3D12Resource *image, D3D12_RESOURCE_STATES expected, const char *role) const
{
    const auto found = states_.find(image);
    if (found == states_.end() || found->second != expected)
        fail(QStringLiteral("D3D12 resource state mismatch for %1, expected %2")
                 .arg(QString::fromLatin1(role), hexCode(expected)));
    ComPtr<ID3D12DebugCommandList> debug;
    if (SUCCEEDED(list_.As(&debug)) && !debug->AssertResourceState(image, 0, expected))
        fail(QStringLiteral("D3D12 debug layer rejected resource state for %1").arg(QString::fromLatin1(role)));
}

void GPUContext::transition(ID3D12Resource *image, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after)
{
    assertState(image, before, "transition");
    if (before == after)
        return;
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    barrier.Transition = {image, D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES, before, after};
    list_->ResourceBarrier(1, &barrier);
    states_[image] = after;
}

void GPUContext::uavBarrier(ID3D12Resource *image)
{
    assertState(image, unordered, "UAV barrier");
    D3D12_RESOURCE_BARRIER barrier{};
    barrier.Type = D3D12_RESOURCE_BARRIER_TYPE_UAV;
    barrier.UAV.pResource = image;
    list_->ResourceBarrier(1, &barrier);
}
}
