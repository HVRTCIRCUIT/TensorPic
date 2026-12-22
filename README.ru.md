# TensorPic

[English](README.md) | Русский

Локальный редактор изображений для Windows x64 на Qt 6 и Direct3D 12. TensorPic обрабатывает PNG, JPEG и WebP с помощью NVIDIA Neural Rendering (NGX Feature 18), позволяет настраивать эффект, просматривать результат и экспортировать изображение.

> **Проверенная конфигурация: GeForce RTX 3050, драйвер NVIDIA 616.92.** На ней подтверждены инициализация и вычисления Feature 18, экспорт изображения и работа с единственным файлом `nvngx_dlssnr.dll` в папке runtime. Другие видеокарты и версии драйвера в TensorPic не проверены. Для проверенной конфигурации используйте драйвер 616.92. Более старые драйверы могут не инициализировать Neural Rendering. [NVIDIA официально поддерживает DLSS 5 на видеокартах RTX 50](https://research.nvidia.com/labs/adlr/DLSS5/).

## Запуск

Получите NR runtime отдельно из дистрибутива, который имеете право использовать. Создайте папку `streamline` в корне проекта TensorPic, рядом с `CMakeLists.txt`. Из корня проекта выполните:

~~~powershell
New-Item -ItemType Directory -Force .\streamline
~~~

Поместите подходящий для своей видеокарты runtime по пути `streamline/nvngx_dlssnr.dll`. Это единственный файл, который нужен TensorPic из этой папки. Установленный драйвер NVIDIA предоставляет ядро NGX. Перед заменой DLL закройте TensorPic.

В таблице приведены хеши SHA-256, проверенные по двум локальным файлам NR 310.8. Сборка для RTX 20/30/40 является экспериментальной сторонней модификацией с недействительной исходной цифровой подписью и без официальной поддержки NVIDIA. Получайте и используйте runtime с соблюдением применимых лицензионных условий.

| Видеокарта | Сборка | SHA-256 |
| --- | --- | --- |
| RTX 50 | NVIDIA 310.8 (оригинал) | `E16BCF15E16E13F527491CDF7845B2FE6521A738D8F7C9C721866A8496E1FC8E` |
| RTX 20 / 30 / 40 | ShortFuse 310.8 (совместимая сборка) | `E67DEE209320CDAFE0E93E45675D7AA34323A53ACC57A72B2E40A181581C989A` |

Из корня проекта выполните команду и сравните хеш со строкой своей видеокарты.

~~~powershell
Get-FileHash .\streamline\nvngx_dlssnr.dll -Algorithm SHA256
~~~

[Тема разработчика ShortFuse](https://discord.com/channels/1408098019194310818/1543976771920330884)

Запустите `build/app/TensorPic.exe`. Программа автоматически находит `streamline` в папке проекта. В Settings также можно указать папку вручную или ввести полный путь к `nvngx_dlssnr.dll`.

Нажмите Probe в Settings, затем откройте изображение и нажмите Render. Save Image позволяет выбрать масштаб 1×, 2×, 3×, 4×, 6× или 8× и смешать эффект с исходным изображением в линейном свете.

Neural Rendering обрабатывает исходное изображение с постоянной обратной глубиной 0.5 и нулевыми векторами движения.

## Сборка

Windows 11 x64, MSVC 2022 с Windows SDK, CMake 3.24+, Ninja, Qt 6.8+ для MSVC x64 (Quick, Quick Controls, Quick Dialogs, Shader Tools). Проверена Qt 6.12.0. Сторонние runtime и локальные настройки подготавливаются отдельно. См. [файлы runtime](runtime/README.ru.md).

Для сборки из чистой копии проекта используйте Developer PowerShell for Visual Studio (x64). Укажите свой путь к Qt.

~~~powershell
$qt = 'D:/Qt/6.12.0/msvc2022_64'
$app = Join-Path $PWD 'build/app'
$env:Path = "$qt/bin;$env:Path"
cmake -S . -B build/native -G Ninja "-DCMAKE_PREFIX_PATH=$qt" -DCMAKE_BUILD_TYPE=Release -DTENSORPIC_PORTABLE=ON "-DTENSORPIC_LOCAL_APP_DIR=$app"
cmake --build build/native --target tensorpic-local-app
.\build\app\TensorPic.exe
~~~

В `build/native` находятся кеш CMake, объектные файлы и промежуточные результаты сборки. После сборки в `build/app` размещаются Qt, плагин WebP, MSVC и собственный модуль `nvngx.dll_tensorpic_nr.dll`.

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
~~~

--driver-ngx позволяет отдельно диагностировать штатный dispatcher драйвера. Основной режим использует прямой D3D12-контракт.

Neural Intensity, Scene Structure, Local Tone, Skin Structure, Style и Automatic Mask передаются модели NGX. Color Strength, Luminance Transfer Strength и Scene Paper-White Scale реализованы проходами TensorPic в HLSL. Эффект параметров модели зависит от версии NR. DLSS Layers применяет модель последовательно к результату предыдущего прохода. Live Preview работает с кадром до 960 px по длинной стороне.

PNG и WebP сохраняют альфа-канал исходника, JPEG экспортируется с качеством 95.

- [Архитектура](docs/architecture.ru.md)
- [Файлы runtime](runtime/README.ru.md)

## Лицензия

Собственный исходный код TensorPic распространяется по [GPL-3.0-only](LICENSE). См. [лицензии и сведения об авторстве сторонних компонентов](LICENSES/README.md) для Qt, Microsoft, NVIDIA и встроенных шрифтов.

This software contains source code provided by NVIDIA Corporation.
