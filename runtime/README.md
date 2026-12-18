# NVIDIA NGX runtime

English | [Русский](README.ru.md) | [README](../README.md)

TensorPic uses a local `streamline` directory at the project root. When a directory is selected, the NR snippet is selected according to the GPU: `nvngx_dlssnr.dll` for RTX 20–40 and `nvngx_dlssnr.dllrtx50xx` for RTX 50 if available. An individual runtime file can also be selected in Settings.

The default depth model path is `runtime/models/depth_anything_v2_vits_dynamic.onnx`. It is used through DirectML when the application is built with ONNX Runtime and a model is selected in Settings.

To build with automatic depth estimation, extract the ONNX Runtime DirectML and DirectML packages into `runtime/sdk`, as described in the [build instructions](../README.md#build-from-source). These local dependencies are excluded from Git and must be obtained separately.
