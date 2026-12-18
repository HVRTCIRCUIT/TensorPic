#include "ngx_abi.h"

// Keep the runtime calls in a separate in-process NGX module. No D3D proxy
// or external process is used; creation, recording and ownership stay with TensorPic.
extern "C" {
__declspec(dllexport) unsigned tpNrInit(NgxSnippetInit call, unsigned long long id,
                                      const wchar_t *path, ID3D12Device *device,
                                      unsigned version, NgxParameters *parameters)
{
    volatile unsigned result = call(id, path, device, version, parameters);
    return result;
}

__declspec(dllexport) unsigned tpNrCreate(NgxCreate call, ID3D12GraphicsCommandList *list,
                                        NgxParameters *parameters, NgxHandle **handle)
{
    volatile unsigned result = call(list, 18, parameters, handle);
    return result;
}

__declspec(dllexport) unsigned tpNrEvaluate(NgxEvaluate call, ID3D12GraphicsCommandList *list,
                                          const NgxHandle *handle, const NgxParameters *parameters)
{
    volatile unsigned result = call(list, handle, parameters, nullptr);
    return result;
}

__declspec(dllexport) unsigned tpNrRelease(NgxRelease call, NgxHandle *handle)
{
    volatile unsigned result = call(handle);
    return result;
}

__declspec(dllexport) unsigned tpNrShutdown(NgxShutdown call, ID3D12Device *device)
{
    volatile unsigned result = call(device);
    return result;
}
}
