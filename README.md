# TensorPic

English | [Русский](README.ru.md)

A local image editor for Windows x64 built with Qt 6 and Direct3D 12. It uses NVIDIA Neural Rendering (NGX Feature 18) to enhance PNG, JPEG and WebP images, with adjustable effects, live preview and depth map export.

## Getting started

Choose the NR 310.8 runtime for your GPU and place it in the project’s `streamline` folder as `nvngx_dlssnr.dll`. To switch versions, close TensorPic and replace this file.

| GPU | Runtime | SHA-256 |
| --- | --- | --- |
| RTX 50 | NVIDIA 310.8 (original) | `E16BCF15E16E13F527491CDF7845B2FE6521A738D8F7C9C721866A8496E1FC8E` |
| RTX 20 / 30 / 40 | ShortFuse 310.8 (compatibility build) | `E67DEE209320CDAFE0E93E45675D7AA34323A53ACC57A72B2E40A181581C989A` |

From the `streamline` folder, run this command and compare the hash with the row for your GPU.

~~~powershell
Get-FileHash .\nvngx_dlssnr.dll -Algorithm SHA256
~~~

[ShortFuse developer thread](https://discord.com/channels/1408098019194310818/1543976771920330884)

Launch `build/app/TensorPic.exe`. TensorPic detects the project’s `streamline` folder automatically. In Settings you can also select a folder or enter the full path to `nvngx_dlssnr.dll`.

An installed NVIDIA driver is required for NGX. Init_Ext, CreateFeature(18), EvaluateFeature(18), GPU command completion and image export have been verified on an RTX 3050 with driver 616.92. RTX 20/40/50 cards have yet to be tested locally.

Click Probe in Settings, open an image and click Render. Save Image supports 1×, 2×, 3×, 4×, 6× and 8× scaling and linear-light blending with the original image.

After a full render or completed live preview, the toolbar displays Image and Depth map. The depth map shows the reversed-Z depth prepared for DLSS, with white representing near objects and black representing distant objects. Depth remains available while adjusting effect settings. When estimated or supplied depth is unavailable, the map displays a constant value of 0.5. In Depth map mode, Save Depth (Ctrl+S) exports a 16-bit grayscale PNG at the selected Upscale Factor.

## Build from source

Requirements include Windows 11 x64, MSVC 2022 with the Windows SDK, CMake 3.24+, Ninja and Qt 6.8+ for MSVC x64 (Quick, Quick Controls, Quick Dialogs and Shader Tools). Qt 6.12.0 has been tested. NVIDIA runtime files, SDK dependencies, ONNX models and local settings must be obtained and configured separately. See [runtime files](runtime/README.md).

To build and deploy a ready-to-run application, open Developer PowerShell for Visual Studio (x64) in the project directory. Set the path to your Qt installation.

~~~powershell
$qt = 'D:/Qt/6.12.0/msvc2022_64'
$app = Join-Path $PWD 'build/app'
$env:Path = "$qt/bin;$env:Path"
cmake -S . -B build/native -G Ninja "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release -DTENSORPIC_PORTABLE=ON "-DTENSORPIC_LOCAL_APP_DIR=$app"
cmake --build build/native --target tensorpic-local-app
.\build\app\TensorPic.exe
~~~

Automatic depth estimation requires [Microsoft.ML.OnnxRuntime.DirectML 1.24.4](https://www.nuget.org/packages/Microsoft.ML.OnnxRuntime.DirectML/1.24.4) and [Microsoft.AI.DirectML 1.15.4](https://www.nuget.org/packages/Microsoft.AI.DirectML/1.15.4). Extract them to `runtime/sdk/ort-dml-1.24.4` and `runtime/sdk/directml-1.15.4`. Configure the build with these additional options before compiling.

~~~powershell
cmake -S . -B build/native "-DTENSORPIC_ORT_DML=$PWD/runtime/sdk/ort-dml-1.24.4" "-DTENSORPIC_DIRECTML=$PWD/runtime/sdk/directml-1.15.4"
cmake --build build/native --target tensorpic-local-app
~~~

`build/native` contains the CMake cache, object files and intermediate build products. `build/app` contains the executables, Qt, the WebP plugin, MSVC runtime, the TensorPic `nvngx.dll_tensorpic_nr.dll` module and ONNX Runtime DirectML when automatic depth estimation is enabled.

The local Qt Creator setup uses the **TensorPic Local Release (Qt 6.12, MSVC 2022)** kit. Ctrl+B builds the `tensorpic-local-app` target, and Ctrl+R launches the application. If a custom `local-msvc2022` preset has been configured in the Git-ignored `CMakeUserPresets.json`, the equivalent commands are

~~~powershell
cmake --preset local-msvc2022
cmake --build --preset local-msvc2022
~~~

## CLI

~~~powershell
$cli = '.\build\app\tensorpic-cli.exe'
& $cli info
& $cli probe --runtime .\streamline --repeat 3
& $cli render --runtime .\streamline -i input.jpg -o result.png --layers 2 --frames 4
& $cli render --runtime .\streamline -i input.jpg -o result.webp --depth-model .\runtime\models\depth_anything_v2_vits_dynamic.onnx
~~~

`--driver-ngx` can be used to diagnose the standard NGX driver dispatcher separately. The primary runtime uses the direct D3D12 interface.

Neural Intensity, Scene Structure, Local Tone, Skin Structure, Style and Automatic Mask are passed to the NGX model. Color Strength, Luminance Transfer Strength and Scene Paper-White Scale use TensorPic HLSL passes. The effect of model parameters depends on the NR version. DLSS Layers applies the model sequentially to the output of the previous pass. Live Preview uses frames up to 960 pixels on the longest edge.

Depth Anything V2 Small uses a local ONNX model via DirectML. A depth map PNG can also be supplied, with white representing near objects. When depth is unavailable, a flat diagnostic depth map is used. PNG and WebP preserve the original alpha channel. JPEG is exported at quality 95.

- [Architecture](docs/architecture.md)
- [Runtime files](runtime/README.md)

## NGX integration references

The direct NR integration was developed using information about NGX calling context, capability parameters and ABI from [OptiScaler_DLSSNR, commit 55bdbca](https://github.com/kkyleeb21/OptiScaler_DLSSNR/tree/55bdbca2011139b07cda640ec32bd98bd8aad08f) ([GPL-3.0](https://github.com/kkyleeb21/OptiScaler_DLSSNR/blob/55bdbca2011139b07cda640ec32bd98bd8aad08f/LICENSE)). Third-party runtimes, SDK files and model weights are excluded from Git. The integration's applicable license terms, including the [NVIDIA DLSS SDK license](https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt), require review before a public release.
