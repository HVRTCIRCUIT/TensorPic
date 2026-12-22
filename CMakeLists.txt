cmake_minimum_required(VERSION 3.24)
project(TensorPic VERSION 0.1.0 LANGUAGES CXX)

if(NOT WIN32 OR NOT MSVC OR NOT CMAKE_CXX_COMPILER_ARCHITECTURE_ID STREQUAL "x64")
    message(FATAL_ERROR "TensorPic requires Windows x64 and the MSVC C++ ABI")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(TENSORPIC_GUI "Build the Qt Quick application" ON)
option(TENSORPIC_PORTABLE "Load GUI plugins from the portable package" OFF)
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
install(TARGETS tensorpic-cli RUNTIME DESTINATION bin)
install(FILES LICENSE DESTINATION bin)
install(DIRECTORY third_party DESTINATION bin)
if(TENSORPIC_GUI)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Quick QuickControls2 QuickDialogs2 ShaderTools)
    qt_add_executable(appTensorPic WIN32 src/application/main.cpp
        src/application/controller.h src/application/controller.cpp)
    set_target_properties(appTensorPic PROPERTIES OUTPUT_NAME TensorPic)
    set_source_files_properties(qml/Main.qml PROPERTIES QT_RESOURCE_ALIAS Main.qml)
    qt_add_qml_module(appTensorPic URI TensorPic QML_FILES qml/Main.qml)
    qt_add_shaders(appTensorPic preview_shaders PREFIX "/" FILES shaders/preview.frag)
    qt_add_resources(appTensorPic interface_fonts PREFIX "/" FILES
        resources/fonts/Manrope-Variable.ttf
        resources/fonts/IBMPlexMono-Regular.ttf
        resources/fonts/MaterialSymbolsRounded-Variable.ttf)
    target_link_libraries(appTensorPic PRIVATE tensorpic_core Qt6::Quick Qt6::QuickControls2 Qt6::QuickDialogs2)
    if(TENSORPIC_PORTABLE)
        target_compile_definitions(appTensorPic PRIVATE TP_PORTABLE)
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
            COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE"
                "$<TARGET_FILE_DIR:appTensorPic>/LICENSE"
            COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/third_party"
                "$<TARGET_FILE_DIR:appTensorPic>/third_party"
            DEPENDS appTensorPic tensorpic-cli
            COMMENT "Deploying local TensorPic app"
            VERBATIM)
    endif()
endif()

