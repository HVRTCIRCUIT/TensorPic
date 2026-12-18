# Архитектура

[English](architecture.md) | Русский | [README](../README.ru.md)

- GPUContext выбирает NVIDIA DXGI-адаптер, владеет D3D12 device, queue, command allocator/list и fence. Состояния собственных текстур отслеживаются при создании и переходах. При доступном debug layer проверяется AssertResourceState.
- DLSSRuntime::init загружает установленный _nvngx.dll и локальный NR snippet по абсолютному пути. Модуль nvngx.dll_tensorpic_nr.dll обеспечивает контекст прямого вызова экспортов NR в том же процессе. Параметры модели записываются в capability map NGX с проверкой float ABI.
- DLSSRuntime::create создаёт именно feature 18, завершает запись команд и дожидается fence до EvaluateFeature. DLSSRuntime::evaluate проверяет размеры/форматы и состояния SRV/UAV, задаёт параметры кадра и вызывает модель. После каждой оценки синхронизируется UAV и очередь GPU.
- src/depth: Depth Anything V2 Small через ONNX Runtime DirectML; формирует относительную reversed-Z глубину.
- src/rendering и shaders: RGBA8 вход, FP16 сигнал, глубина R32_FLOAT, нулевые motion vectors R16G16_FLOAT, проверка всех RGB-каналов после fence, композиция и экспорт.
- Controller выполняет команды в одном QThread внутри GUI процесса, повторно использует GPUContext, получает Qt/NGX-лог через queued signals. CLI использует ту же реализацию команд. Cancel запрашивает отмену между безопасными GPU-этапами, текущий fence необходимо дождаться.

## Жизненный цикл

Собственный NR feature, capability parameters и snippet shutdown освобождаются после выполнения GPU-команд. На драйвере 616.92 вызов shutdown установленного _nvngx.dll после прямого NR приводит к access violation, поэтому driver core остаётся резидентным до завершения процесса, а D3D12 device переиспользуется. Три последовательных Probe и GUI Probe + Render прошли в одном процессе.

## Контракт изображения

Модель получает полный статичный кадр, sRGB в FP16, reversed-Z глубину, нулевой motion и совпадающие subrect. History сбрасывается на начале слоя. Выход предварительно заполняется маркером, после GPU fence проверяется на незаписанные и нечисловые RGB. Probe дополнительно требует изменения диагностического кадра.

Color Strength управляет хроматической составляющей разницы исходного и модельного изображения. Luminance Transfer Strength управляет яркостной составляющей. Paper-White Scale меняет экспозицию модельного входа с обратным преобразованием на выходе. Это собственный SDR-контракт TensorPic. Модельные параметры задаются до CreateFeature и повторяются при EvaluateFeature.

Обрабатывается полный кадр. Поддержка модели зависит от ABI конкретной версии и драйвера. Максимальная сторона текстуры 16384, WebP ограничен 16383. Оценка VRAM включает собственные текстуры; размер закрытых модельных аллокаций определяется runtime.
