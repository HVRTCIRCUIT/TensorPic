# Architecture

English | [Русский](architecture.ru.md) | [README](../README.md)

> **Tested configuration: GeForce RTX 3050, NVIDIA driver 616.92.** Neural Rendering Feature 18 initialization, evaluation, image export and a runtime folder containing only `nvngx_dlssnr.dll` have been verified on this setup. Other GPUs and driver versions are unverified in TensorPic. Use driver 616.92 for the tested configuration. Older drivers may fail to initialize Neural Rendering. [NVIDIA officially supports DLSS 5 on RTX 50 series GPUs](https://research.nvidia.com/labs/adlr/DLSS5/).

- `GPUContext` selects the NVIDIA DXGI adapter and owns the D3D12 device, queue, command allocator, command list and fence. Resource states are tracked on creation and transitions. When the debug layer is available, `AssertResourceState` is used to validate states.
- `DLSSRuntime::init` loads the installed `_nvngx.dll` and local NR snippet by absolute path. The `nvngx.dll_tensorpic_nr.dll` module provides the calling context for direct invocation of NR exports within the same process. Model parameters are written to the NGX capability map with float ABI validation.
- `DLSSRuntime::create` creates feature 18, completes command recording and waits for the fence before evaluation. `DLSSRuntime::evaluate` checks resource sizes, formats and SRV/UAV states, sets frame parameters and invokes the model. The UAV and GPU queue are synchronized after each evaluation.
- `src/rendering` and `shaders` handle RGBA8 input, FP16 color, R32_FLOAT depth, zero R16G16_FLOAT motion vectors, RGB validation after fence completion, compositing and export.
- `Controller` executes commands in a single QThread within the GUI process, reuses the GPU context and receives Qt/NGX logs through queued signals. The CLI uses the same command implementation. Cancel requests cancellation between safe GPU stages after the current fence completes.

## Lifecycle

The NR feature and capability parameters are released, and the snippet is shut down after GPU commands complete. With driver 616.92, calling shutdown on the installed `_nvngx.dll` after direct NR causes an access violation. The driver core therefore remains resident until process exit, and the D3D12 device is reused. Three consecutive Probe operations and a GUI Probe followed by Render succeeded within a single process.

## Image contract

The model receives a full static frame, FP16 sRGB color, constant reversed-Z depth (0.5), zero motion vectors and matching subrects. History is reset at the start of each layer. The output is prefilled with a sentinel value, then checked for unwritten or non-finite RGB values after the GPU fence completes. Probe additionally requires a detectable change in the diagnostic frame.

Color Strength controls the chromatic component of the difference between the source and model output. Luminance Transfer Strength controls the luminance component. Paper-White Scale adjusts the model input exposure and applies its inverse to the output. This defines TensorPic's SDR contract. Model parameters are set before CreateFeature and reapplied during EvaluateFeature.

The full frame is processed. Model support depends on the specific runtime ABI and driver. Maximum texture dimensions are 16384 pixels per side, and WebP is limited to 16383. VRAM estimates cover TensorPic-owned textures. The runtime manages its internal model allocations.
