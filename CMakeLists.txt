cmake_minimum_required(VERSION 3.20)
project(PUBG-AiAim LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(IMGUI_DIR "${CMAKE_SOURCE_DIR}/third_party/imgui")
set(ORT_DIR "${CMAKE_SOURCE_DIR}/third_party/onnxruntime")

if(NOT EXISTS "${IMGUI_DIR}/imgui.cpp")
    message(FATAL_ERROR "Dear ImGui not found at ${IMGUI_DIR}. Run setup.ps1 first.")
endif()
if(NOT EXISTS "${ORT_DIR}/include/onnxruntime_cxx_api.h")
    message(FATAL_ERROR "ONNX Runtime not found at ${ORT_DIR}. Run setup.ps1 first.")
endif()

add_executable(aiaim WIN32
    src/main.cpp
    src/common.cpp
    src/config.cpp
    src/weapons.cpp
    src/capture.cpp
    src/detector.cpp
    src/mouse.cpp
    src/aim.cpp
    src/app.cpp
    src/overlay.cpp
    ${IMGUI_DIR}/imgui.cpp
    ${IMGUI_DIR}/imgui_draw.cpp
    ${IMGUI_DIR}/imgui_tables.cpp
    ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/backends/imgui_impl_win32.cpp
    ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
)

target_include_directories(aiaim PRIVATE
    src
    ${IMGUI_DIR}
    ${IMGUI_DIR}/backends
    ${ORT_DIR}/include
    ${CMAKE_SOURCE_DIR}/third_party/nlohmann
)

target_compile_definitions(aiaim PRIVATE
    UNICODE
    _UNICODE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
)

if(EXISTS "${ORT_DIR}/include/dml_provider_factory.h")
    target_compile_definitions(aiaim PRIVATE AIAIM_USE_DML=1)
    message(STATUS "DirectML execution provider enabled")
endif()

if(MSVC)
    target_compile_options(aiaim PRIVATE /utf-8 /W3 /permissive- /EHsc)
    target_compile_definitions(aiaim PRIVATE _CRT_SECURE_NO_WARNINGS)
endif()

target_link_libraries(aiaim PRIVATE
    d3d11
    d3d12
    dxgi
    d3dcompiler
    dwmapi
    winmm
    ws2_32
    user32
    gdi32
    shell32
    "${ORT_DIR}/lib/onnxruntime.lib"
)

set_target_properties(aiaim PROPERTIES
    OUTPUT_NAME "PUBG-AiAim"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:aiaim>"
)

add_custom_command(TARGET aiaim POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:aiaim>/models"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:aiaim>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ORT_DIR}/lib/onnxruntime.dll" "$<TARGET_FILE_DIR:aiaim>/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ORT_DIR}/lib/onnxruntime_providers_shared.dll" "$<TARGET_FILE_DIR:aiaim>/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/models/yolo26s.onnx" "$<TARGET_FILE_DIR:aiaim>/models/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/assets/weapons.json" "$<TARGET_FILE_DIR:aiaim>/assets/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/config.example.json" "$<TARGET_FILE_DIR:aiaim>/config.example.json"
)
