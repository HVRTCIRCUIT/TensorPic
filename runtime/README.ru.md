# NVIDIA NGX runtime

[English](README.md) | Русский | [README](../README.ru.md)

TensorPic использует локальную папку streamline. При выборе папки имя nr snippet определяется по видеокарте: RTX 20–40 — nvngx_dlssnr.dll, RTX 50 — nvngx_dlssnr.dllrtx50xx (если файл присутствует). Полный путь к runtime также можно задать в Settings.

Модель глубины находится в runtime/models/depth_anything_v2_vits_dynamic.onnx. Она используется через DirectML, если сборка включает ONNX Runtime и включён выбор модели в Settings.

Локальные зависимости исключены из Git и должны быть подготовлены отдельно. См. [инструкцию по сборке](../README.ru.md#сборка).
