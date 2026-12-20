# NVIDIA NGX runtime

[English](README.md) | Русский | [README](../README.ru.md)

Установите сборку для своей видеокарты под именем `streamline/nvngx_dlssnr.dll`. Хеши SHA-256 и команда проверки приведены в [инструкции по запуску](../README.ru.md#запуск).

Модель глубины находится в runtime/models/depth_anything_v2_vits_dynamic.onnx. Она используется через DirectML, если сборка включает ONNX Runtime и включён выбор модели в Settings.

Локальные зависимости исключены из Git и должны быть подготовлены отдельно. См. [инструкцию по сборке](../README.ru.md#сборка).
