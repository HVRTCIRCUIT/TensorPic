#pragma once

#include <QtGui/QImage>
#include <QString>
#include <d3d12.h>
#include <dxgi1_6.h>
#include <wrl/client.h>
#include <unordered_map>

namespace tp {
using Microsoft::WRL::ComPtr;
using Texture = ComPtr<ID3D12Resource>;

[[noreturn]] void fail(const QString &message);
void check(HRESULT result, const char *operation);
QString hexCode(quint32 value);

struct VideoMemory {
    quint64 usage = 0;
    quint64 budget = 0;
    quint64 dedicated = 0;
};

class GPUContext {
public:
    GPUContext();
    ~GPUContext();
    GPUContext(const GPUContext &) = delete;
    QString adapterName() const;
    QString driverVersion() const;
    VideoMemory memory() const;
    ID3D12Device *device() const { return device_.Get(); }
    ID3D12CommandQueue *queue() const { return queue_.Get(); }
    ID3D12GraphicsCommandList *commands() const { return list_.Get(); }
    void begin();
    void submit();
    void resetResourceTracking() { states_.clear(); }
    Texture image(QSize size, DXGI_FORMAT format, D3D12_RESOURCE_STATES state,
                  D3D12_RESOURCE_FLAGS flags = D3D12_RESOURCE_FLAG_NONE);
    Texture upload(ID3D12Resource *image, const void *pixels, qsizetype stride,
                   D3D12_RESOURCE_STATES after);
    Texture readback(ID3D12Resource *image, D3D12_PLACED_SUBRESOURCE_FOOTPRINT &layout);
    void transition(ID3D12Resource *image, D3D12_RESOURCE_STATES before, D3D12_RESOURCE_STATES after);
    void assertState(ID3D12Resource *image, D3D12_RESOURCE_STATES expected, const char *role) const;
    void uavBarrier(ID3D12Resource *image);
private:
    Texture buffer(quint64 bytes, D3D12_HEAP_TYPE type, D3D12_RESOURCE_STATES state);
    ComPtr<IDXGIAdapter1> adapter_;
    DXGI_ADAPTER_DESC1 description_{};
    ComPtr<ID3D12Device> device_;
    ComPtr<ID3D12CommandQueue> queue_;
    ComPtr<ID3D12CommandAllocator> allocator_;
    ComPtr<ID3D12GraphicsCommandList> list_;
    ComPtr<ID3D12Fence> fence_;
    HANDLE event_ = nullptr;
    quint64 nextFence_ = 0;
    bool recording_ = false;
    std::unordered_map<ID3D12Resource *, D3D12_RESOURCE_STATES> states_;
};
inline constexpr auto shaderRead = D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
inline constexpr auto unordered = D3D12_RESOURCE_STATE_UNORDERED_ACCESS;
}
