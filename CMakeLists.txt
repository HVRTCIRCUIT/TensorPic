cmake_minimum_required(VERSION 3.24)
project(TensorPic VERSION 0.1.0 LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
    message(FATAL_ERROR "TensorPic requires Windows x64 and the MSVC C++ ABI")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(TENSORPIC_GUI "Build the Qt Quick application" ON)
option(TENSORPIC_PORTABLE "Load GUI plugins from the portable package" OFF)
set(TENSORPIC_ORT_DML "" CACHE PATH "Extracted Microsoft.ML.OnnxRuntime.DirectML NuGet package")
set(TENSORPIC_DIRECTML "" CACHE PATH "Extracted Microsoft.AI.DirectML NuGet package")
set(TENSORPIC_LOCAL_APP_DIR "" CACHE PATH "Local directory for the ready-to-run Windows app")
if(TENSORPIC_LOCAL_APP_DIR)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${TENSORPIC_LOCAL_APP_DIR}")
endif()
find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui)
qt_standard_project_setup(REQUIRES 6.8)

add_library(tensorpic_core STATIC
    src/gpu/gpu.cpp
    src/dlss/ngx.cpp
    src/rendering/processor.cpp
    src/application/commands.cpp
)
target_include_directories(tensorpic_core PUBLIC src)
target_compile_definitions(tensorpic_core PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
target_link_libraries(tensorpic_core PUBLIC Qt6::Gui d3d12 dxgi d3dcompiler version advapi32 user32)
add_library(tensorpic_nr_calls SHARED src/dlss/nr_calls.cpp)
set_target_properties(tensorpic_nr_calls PROPERTIES OUTPUT_NAME "nvngx.dll_tensorpic_nr" PREFIX "")
target_link_libraries(tensorpic_core PUBLIC tensorpic_nr_calls)
install(TARGETS tensorpic_nr_calls RUNTIME DESTINATION bin)
qt_add_resources(tensorpic_core gpu_shaders PREFIX "/" FILES shaders/pipeline.hlsl)

qt_add_executable(tensorpic-cli src/application/cli.cpp)
target_link_libraries(tensorpic-cli PRIVATE tensorpic_core)
if(TENSORPIC_ORT_DML OR TENSORPIC_DIRECTML)
    set(ort_native "${TENSORPIC_ORT_DML}/runtimes/win-x64/native")
    set(dml_native "${TENSORPIC_DIRECTML}/bin/x64-win")
    foreach(required_file IN ITEMS
            "${TENSORPIC_ORT_DML}/build/native/include/dml_provider_factory.h"
            "${ort_native}/onnxruntime.lib"
            "${TENSORPIC_DIRECTML}/include/DirectML.h"
            "${dml_native}/DirectML.lib")
        if(NOT EXISTS "${required_file}")
            message(FATAL_ERROR "Missing optional depth dependency: ${required_file}")
        endif()
    endforeach()
    target_sources(tensorpic_core PRIVATE src/depth/estimator.cpp)
    target_compile_definitions(tensorpic_core PUBLIC TP_HAS_DEPTH_MODEL)
    target_include_directories(tensorpic_core SYSTEM PRIVATE
        "${TENSORPIC_ORT_DML}/build/native/include" "${TENSORPIC_DIRECTML}/include")
    target_link_libraries(tensorpic_core PUBLIC "${ort_native}/onnxruntime.lib" "${dml_native}/DirectML.lib")
    set(depth_dlls "${ort_native}/onnxruntime.dll" "${ort_native}/onnxruntime_providers_shared.dll"
                   "${dml_native}/DirectML.dll")
    add_custom_command(TARGET tensorpic-cli POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${depth_dlls} "$<TARGET_FILE_DIR:tensorpic-cli>" VERBATIM)
    install(FILES ${depth_dlls} DESTINATION bin)
endif()

install(TARGETS tensorpic-cli RUNTIME DESTINATION bin)
if(TENSORPIC_GUI)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 QuickDialogs2 ShaderTools)
    qt_add_executable(appTensorPic WIN32 src/application/main.cpp
        src/application/controller.h src/application/controller.cpp)
    set_target_properties(appTensorPic PROPERTIES OUTPUT_NAME TensorPic)
    set_source_files_properties(qml/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
    qt_add_qml_module(appTensorPic URI TensorPic QML_FILES qml/Main.qml)
    qt_add_shaders(appTensorPic preview_shaders PREFIX "/" FILES shaders/preview.frag)
    target_link_libraries(appTensorPic PRIVATE tensorpic_core Qt6::Quick Qt6::QuickControls2 Qt6::QuickDialogs2)
    if(TENSORPIC_PORTABLE)
        target_compile_definitions(appTensorPic PRIVATE TP_PORTABLE)
    endif()
    if(TENSORPIC_ORT_DML)
        target_compile_definitions(appTensorPic PRIVATE TP_HAS_DEPTH_MODEL)
    endif()
    add_dependencies(appTensorPic tensorpic-cli)
    install(TARGETS appTensorPic RUNTIME DESTINATION bin)

    if(TENSORPIC_LOCAL_APP_DIR)
        set(CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS_SKIP TRUE)
        include(InstallRequiredSystemLibraries)
        set(local_qt_conf "${CMAKE_CURRENT_BINARY_DIR}/tensorpic-local-qt.conf")
        file(WRITE "${local_qt_conf}" "[Paths]\nPrefix = .\nPlugins = plugins\nQmlImports = qml\nTranslations = translations\n")
        add_custom_target(tensorpic-local-app ALL
            COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:appTensorPic>/plugins"
            COMMAND Qt6::windeployqt --verbose 0 --release --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/qml"
                --plugindir "$<TARGET_FILE_DIR:appTensorPic>/plugins"
                --no-compiler-runtime --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler
                --skip-plugin-types qmltooling --include-plugins qjpeg,qwebp
                "$<TARGET_FILE:appTensorPic>" "$<TARGET_FILE:tensorpic-cli>"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_INSTALL_SYSTEM_RUNTIME_LIBS}
                "$<TARGET_FILE_DIR:appTensorPic>"
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${local_qt_conf}"
                "$<TARGET_FILE_DIR:appTensorPic>/qt.conf"
            DEPENDS appTensorPic tensorpic-cli
            COMMENT "Deploying local TensorPic app"
            VERBATIM)
    endif()
endif()

