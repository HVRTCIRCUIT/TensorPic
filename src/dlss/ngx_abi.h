#pragma once
#include <d3d12.h>

struct NgxHandle;
struct ID3D11Resource;

// ABI declarations corresponding to NVSDK_NGX_Parameter in nvsdk_ngx_params.h.
// Copyright (c) 2019-2022 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
// This software contains source code provided by NVIDIA Corporation.
// NVIDIA material remains subject to its applicable SDK license.
// Windows x64 NGX parameter vtable. Overload order is part of the ABI.
struct NgxParameters {
    virtual void Set(const char *, unsigned long long) = 0;
    virtual void Set(const char *, float) = 0;
    virtual void Set(const char *, double) = 0;
    virtual void Set(const char *, unsigned) = 0;
    virtual void Set(const char *, int) = 0;
    virtual void Set(const char *, ID3D11Resource *) = 0;
    virtual void Set(const char *, ID3D12Resource *) = 0;
    virtual void Set(const char *, void *) = 0;
    virtual unsigned Get(const char *, unsigned long long *) const = 0;
    virtual unsigned Get(const char *, float *) const = 0;
    virtual unsigned Get(const char *, double *) const = 0;
    virtual unsigned Get(const char *, unsigned *) const = 0;
    virtual unsigned Get(const char *, int *) const = 0;
    virtual unsigned Get(const char *, ID3D11Resource **) const = 0;
    virtual unsigned Get(const char *, ID3D12Resource **) const = 0;
    virtual unsigned Get(const char *, void **) const = 0;
};

struct NgxCommonInfo {
    struct { const wchar_t *const *paths; unsigned count; } search;
    void *internal;
    struct { void (*callback)(const char *, int, int); int level; bool suppressOtherSinks; } logging;
};
static_assert(sizeof(NgxCommonInfo) == 40);

using NgxInit = unsigned (*)(const char *, int, const char *, const wchar_t *,
                             ID3D12Device *, unsigned, const NgxCommonInfo *);
using NgxSnippetInit = unsigned (*)(unsigned long long, const wchar_t *, ID3D12Device *,
                                    unsigned, NgxParameters *);
using NgxCapabilities = unsigned (*)(NgxParameters **);
using NgxDestroy = unsigned (*)(NgxParameters *);
using NgxCreate = unsigned (*)(ID3D12GraphicsCommandList *, int, NgxParameters *, NgxHandle **);
using NgxEvaluate = unsigned (*)(ID3D12GraphicsCommandList *, const NgxHandle *,
                                 const NgxParameters *, void (*)(float, bool &));
using NgxRelease = unsigned (*)(NgxHandle *);
using NgxShutdown = unsigned (*)(ID3D12Device *);
