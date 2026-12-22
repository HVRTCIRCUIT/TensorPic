# TensorPic

English | [Русский](README.ru.md)

A local image editor for Windows x64 built with Qt 6 and Direct3D 12. It uses NVIDIA Neural Rendering (NGX Feature 18) to enhance PNG, JPEG and WebP images, with adjustable effects, live preview and image export.

> **Tested configuration: GeForce RTX 3050, NVIDIA driver 616.92.** Neural Rendering Feature 18 initialization, evaluation, image export and a runtime folder containing only `nvngx_dlssnr.dll` have been verified on this setup. Other GPUs and driver versions are unverified in TensorPic. Use driver 616.92 for the tested configuration. Older drivers may fail to initialize Neural Rendering. [NVIDIA officially supports DLSS 5 on RTX 50 series GPUs](https://research.nvidia.com/labs/adlr/DLSS5/).

## Getting started

Obtain the NR runtime separately from a distribution you are entitled to use. Create a folder named `streamline` in the TensorPic project root, next to `CMakeLists.txt`. From the project root, run:

~~~powershell
New-Item -ItemType Directory -Force .\streamline
~~~

Place the runtime for your GPU at `streamline/nvngx_dlssnr.dll`. This is the only file TensorPic needs from that folder; the installed NVIDIA driver supplies the NGX core. Close TensorPic before replacing the DLL.

The table lists the SHA-256 hashes verified against the two local NR 310.8 files. The RTX 20/30/40 build is an experimental third-party modification whose original digital signature no longer validates, without official NVIDIA support. Obtain and use runtime files subject to their applicable license terms.

| GPU | Runtime | SHA-256 |
| --- | --- | --- |
| RTX 50 | NVIDIA 310.8 (original) | `E16BCF15E16E13F527491CDF7845B2FE6521A738D8F7C9C721866A8496E1FC8E` |
| RTX 20 / 30 / 40 | ShortFuse 310.8 (compatibility build) | `E67DEE209320CDAFE0E93E45675D7AA34323A53ACC57A72B2E40A181581C989A` |

From the project root, run this command and compare the hash with the row for your GPU.

~~~powershell
Get-FileHash .\streamline\nvngx_dlssnr.dll -Algorithm SHA256
~~~

[ShortFuse developer thread](https://discord.com/channels/1408098019194310818/1543976771920330884)

Launch `build/app/TensorPic.exe`. TensorPic detects the project’s `streamline` folder automatically. In Settings you can also select a folder or enter the full path to `nvngx_dlssnr.dll`.

Click Probe in Settings, open an image and click Render. Save Image supports 1×, 2×, 3×, 4×, 6× and 8× scaling and linear-light blending with the original image.

Neural Rendering processes the input image with a constant reversed-Z depth of 0.5 and zero motion vectors.

## Build from source

Requirements include Windows 11 x64, MSVC 2022 with the Windows SDK, CMake 3.24+, Ninja and Qt 6.8+ for MSVC x64 (Quick, Quick Controls, Quick Dialogs and Shader Tools). Qt 6.12.0 has been tested. NVIDIA runtime files and local settings must be obtained and configured separately. See [runtime files](runtime/README.md).

To build and deploy a ready-to-run application, open Developer PowerShell for Visual Studio (x64) in the project directory. Set the path to your Qt installation.

~~~powershell
$qt = 'D:/Qt/6.12.0/msvc2022_64'
$app = Join-Path $PWD 'build/app'
$env:Path = "$qt/bin;$env:Path"
cmake -S . -B build/native -G Ninja "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release -DTENSORPIC_PORTABLE=ON "-DTENSORPIC_LOCAL_APP_DIR=$app"
cmake --build build/native --target tensorpic-local-app
.\build\app\TensorPic.exe
~~~

`build/native` contains the CMake cache, object files and intermediate build products. `build/app` contains the executables, Qt, the WebP plugin, MSVC runtime and the TensorPic `nvngx.dll_tensorpic_nr.dll` module.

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
~~~

`--driver-ngx` can be used to diagnose the standard NGX driver dispatcher separately. The primary runtime uses the direct D3D12 interface.

Neural Intensity, Scene Structure, Local Tone, Skin Structure, Style and Automatic Mask are passed to the NGX model. Color Strength, Luminance Transfer Strength and Scene Paper-White Scale use TensorPic HLSL passes. The effect of model parameters depends on the NR version. DLSS Layers applies the model sequentially to the output of the previous pass. Live Preview uses frames up to 960 pixels on the longest edge.

PNG and WebP preserve the original alpha channel. JPEG is exported at quality 95.

- [Architecture](docs/architecture.md)
- [Runtime files](runtime/README.md)

## License

TensorPic’s original source code is licensed under [GPL-3.0-only](LICENSE). See [third-party notices and font licenses](LICENSES/README.md) for Qt, Microsoft, NVIDIA and the bundled fonts.

This software contains source code provided by NVIDIA Corporation.
