#pragma once
#include "ngx_abi.h"

extern "C" {
__declspec(dllimport) unsigned tpNrInit(NgxSnippetInit, unsigned long long, const wchar_t *,
                                      ID3D12Device *, unsigned, NgxParameters *);
__declspec(dllimport) unsigned tpNrCreate(NgxCreate, ID3D12GraphicsCommandList *, NgxParameters *, NgxHandle **);
__declspec(dllimport) unsigned tpNrEvaluate(NgxEvaluate, ID3D12GraphicsCommandList *, const NgxHandle *,
                                          const NgxParameters *);
__declspec(dllimport) unsigned tpNrRelease(NgxRelease, NgxHandle *);
__declspec(dllimport) unsigned tpNrShutdown(NgxShutdown, ID3D12Device *);
}
