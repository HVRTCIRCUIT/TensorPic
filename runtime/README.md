# NVIDIA NGX runtime

English | [Русский](README.ru.md) | [README](../README.md)

Install the runtime for your GPU as `streamline/nvngx_dlssnr.dll`. The [setup instructions](../README.md#getting-started) list the SHA-256 hashes and verification command.

The default depth model path is `runtime/models/depth_anything_v2_vits_dynamic.onnx`. It is used through DirectML when the application is built with ONNX Runtime and a model is selected in Settings.

To build with automatic depth estimation, extract the ONNX Runtime DirectML and DirectML packages into `runtime/sdk`, as described in the [build instructions](../README.md#build-from-source). These local dependencies are excluded from Git and must be obtained separately.
