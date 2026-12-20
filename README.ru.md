# TensorPic

[English](README.md) | Русский

Локальный редактор изображений для Windows x64 на Qt 6 и Direct3D 12. TensorPic обрабатывает PNG, JPEG и WebP с помощью NVIDIA Neural Rendering (NGX Feature 18), позволяет настраивать эффект, просматривать результат и экспортировать карту глубины.

## Запуск

Выберите сборку NR 310.8 для своей видеокарты и поместите её в папку `streamline` под именем `nvngx_dlssnr.dll`. Чтобы переключить сборку, закройте TensorPic и замените этот файл.

| Видеокарта | Сборка | SHA-256 |
| --- | --- | --- |
| RTX 50 | NVIDIA 310.8 (оригинал) | `E16BCF15E16E13F527491CDF7845B2FE6521A738D8F7C9C721866A8496E1FC8E` |
| RTX 20 / 30 / 40 | ShortFuse 310.8 (совместимая сборка) | `E67DEE209320CDAFE0E93E45675D7AA34323A53ACC57A72B2E40A181581C989A` |

Из папки `streamline` выполните команду и сравните хеш со строкой своей видеокарты.

~~~powershell
Get-FileHash .\nvngx_dlssnr.dll -Algorithm SHA256
~~~

[Тема разработчика ShortFuse](https://discord.com/channels/1408098019194310818/1543976771920330884)

Запустите `build/app/TensorPic.exe`. Программа автоматически находит `streamline` в папке проекта. В Settings также можно указать папку вручную или ввести полный путь к `nvngx_dlssnr.dll`.

Установленный драйвер NVIDIA необходим для работы NGX. На RTX 3050 с драйвером 616.92 подтверждены Init_Ext, CreateFeature(18), EvaluateFeature(18), завершение GPU-команд и запись изображения. RTX 20/40/50 локально не проверены.

Нажмите Probe в Settings, затем откройте изображение и нажмите Render. Save Image позволяет выбрать масштаб 1×, 2×, 3×, 4×, 6× или 8× и смешать эффект с исходным изображением в линейном свете.

После полного Render или завершённого Live Preview в верхней панели появятся Image и Depth map. Depth map показывает карту обратной глубины, подготовленную для DLSS, с белым для ближних и чёрным для дальних участков. При изменении настроек эффекта карта глубины остаётся доступной. При отсутствии оценённой или заданной глубины отображается плоская карта 0.5. В режиме Depth map кнопка Save Depth (Ctrl+S) экспортирует 16-битный оттеночный PNG в размерах выбранного Upscale Factor.

## Сборка

Windows 11 x64, MSVC 2022 с Windows SDK, CMake 3.24+, Ninja, Qt 6.8+ для MSVC x64 (Quick, Quick Controls, Quick Dialogs, Shader Tools). Проверена Qt 6.12.0. Сторонние runtime, SDK, модели ONNX и локальные настройки подготавливаются отдельно. См. [файлы runtime](runtime/README.ru.md).

Для сборки из чистой копии проекта используйте Developer PowerShell for Visual Studio (x64). Укажите свой путь к Qt.

~~~powershell
$qt = 'D:/Qt/6.12.0/msvc2022_64'
$app = Join-Path $PWD 'build/app'
$env:Path = "$qt/bin;$env:Path"
cmake -S . -B build/native -G Ninja "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release -DTENSORPIC_PORTABLE=ON "-DTENSORPIC_LOCAL_APP_DIR=$app"
cmake --build build/native --target tensorpic-local-app
.\build\app\TensorPic.exe
~~~

Для автоматической глубины нужны пакеты [Microsoft.ML.OnnxRuntime.DirectML 1.24.4](https://www.nuget.org/packages/Microsoft.ML.OnnxRuntime.DirectML/1.24.4) и [Microsoft.AI.DirectML 1.15.4](https://www.nuget.org/packages/Microsoft.AI.DirectML/1.15.4). Распакуйте их в `runtime/sdk/ort-dml-1.24.4` и `runtime/sdk/directml-1.15.4`, затем выполните конфигурацию с дополнительными параметрами.

~~~powershell
cmake -S . -B build/native "-DTENSORPIC_ORT_DML=$PWD/runtime/sdk/ort-dml-1.24.4" "-DTENSORPIC_DIRECTML=$PWD/runtime/sdk/directml-1.15.4"
cmake --build build/native --target tensorpic-local-app
~~~

В `build/native` находятся кеш CMake, объектные файлы и промежуточные результаты сборки. После сборки в `build/app` размещаются Qt, плагин WebP, MSVC, собственный модуль `nvngx.dll_tensorpic_nr.dll` и ONNX Runtime DirectML при включении автоматической глубины.

В локальной настройке Qt Creator используется kit **TensorPic Local Release (Qt 6.12, MSVC 2022)**. Ctrl+B собирает цель `tensorpic-local-app`, Ctrl+R запускает приложение.

Если настроен собственный preset `local-msvc2022` в игнорируемом Git файле `CMakeUserPresets.json`, сборку можно выполнить из Developer PowerShell for Visual Studio (x64).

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

--driver-ngx позволяет отдельно диагностировать штатный dispatcher драйвера. Основной режим использует прямой D3D12-контракт.

Neural Intensity, Scene Structure, Local Tone, Skin Structure, Style и Automatic Mask передаются модели NGX. Color Strength, Luminance Transfer Strength и Scene Paper-White Scale реализованы проходами TensorPic в HLSL. Эффект параметров модели зависит от версии NR. DLSS Layers применяет модель последовательно к результату предыдущего прохода. Live Preview работает с кадром до 960 px по длинной стороне.

Depth Anything V2 Small использует локальную модель DirectML; также можно выбрать PNG с картой глубины (белый соответствует близким объектам). Без карты применяется плоская диагностическая глубина. PNG и WebP сохраняют альфа-канал исходника, JPEG экспортируется с качеством 95.

- [Архитектура](docs/architecture.ru.md)
- [Файлы runtime](runtime/README.ru.md)

## Происхождение NGX-интеграции

При разработке прямого режима NR использованы сведения о контексте вызова NGX, capability parameters и ABI из [OptiScaler_DLSSNR, commit 55bdbca](https://github.com/kkyleeb21/OptiScaler_DLSSNR/tree/55bdbca2011139b07cda640ec32bd98bd8aad08f) ([GPL-3.0](https://github.com/kkyleeb21/OptiScaler_DLSSNR/blob/55bdbca2011139b07cda640ec32bd98bd8aad08f/LICENSE)). Сторонние runtime, SDK и веса моделей исключены из Git. Перед публичным релизом требуется проверка лицензионных условий интеграции, включая [лицензию NVIDIA DLSS SDK](https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt).
