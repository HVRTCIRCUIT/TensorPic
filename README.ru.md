# TensorPic

[English](README.md) | Русский

Локальное приложение Windows x64 / Qt 6 / Direct3D 12 для Neural Rendering (NGX Feature 18) и обработки PNG, JPEG, WebP.

## Запуск

Откройте build/app/TensorPic.exe. В Settings укажите папку streamline либо конкретный файл NR. При запуске из build/app папка проекта находится автоматически.

| Видеокарта | Файл из streamline |
| --- | --- |
| GeForce RTX 20/30/40 | nvngx_dlssnr.dll |
| GeForce RTX 50 | nvngx_dlssnr.dllrtx50xx |

В режиме выбора папки приложение выбирает оригинал для RTX 50 автоматически, с возможностью указать полный путь вручную. Установленный драйвер NVIDIA необходим для работы NGX. На RTX 3050 с драйвером 616.92 подтверждены Init_Ext, CreateFeature(18), EvaluateFeature(18), завершение GPU-команд и запись изображения. RTX 20/40/50 локально не проверены.

Нажмите Probe в Settings, затем откройте изображение и нажмите Render. Save Image позволяет выбрать масштаб 1×, 2×, 3×, 4×, 6× или 8× и смешать эффект с исходным изображением в линейном свете.

После полного Render или завершённого Live Preview в верхней панели появятся Image и Depth map. Depth map показывает карту обратной глубины, подготовленную для DLSS, с белым для ближних и чёрным для дальних участков. При изменении настроек эффекта карта глубины остаётся доступной. При отсутствии оценённой или заданной глубины отображается плоская карта 0.5. В режиме Depth map кнопка Save Depth (Ctrl+S) экспортирует 16-битный оттеночный PNG в размерах выбранного Upscale Factor.

## Сборка

Windows 11 x64, MSVC 2022 с Windows SDK, CMake 3.24+, Ninja, Qt 6.8+ для MSVC x64 (Quick, Quick Controls, Quick Dialogs, Shader Tools). Проверена Qt 6.12.0.

В локальной настройке Qt Creator используется kit **TensorPic Local Release (Qt 6.12, MSVC 2022)**. Ctrl+B собирает цель `tensorpic-local-app`, Ctrl+R запускает приложение. `build/native` содержит кеш CMake, объектные файлы и промежуточную сборку, а исполняемые файлы, Qt и runtime DLL размещаются в `build/app`. Локальные SDK для сборки находятся в `runtime/sdk`.

Если настроен собственный preset `local-msvc2022` в игнорируемом Git файле `CMakeUserPresets.json`, сборку можно выполнить из Developer PowerShell for Visual Studio (x64).

~~~powershell
cmake --preset local-msvc2022
cmake --build --preset local-msvc2022
.\build\app\TensorPic.exe
~~~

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

После сборки в `build/app` размещаются Qt, плагин WebP, MSVC, собственный модуль `nvngx.dll_tensorpic_nr.dll` и ONNX Runtime DirectML при включении автоматической глубины. Сторонние runtime, SDK и модели необходимо подготовить отдельно. Параметр TENSORPIC_PORTABLE=ON предназначен для автономного размещения DLL и плагинов.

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
