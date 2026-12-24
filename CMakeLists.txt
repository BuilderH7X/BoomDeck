cmake_minimum_required(VERSION 3.20)
project(BoomDeck LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)

if(MSVC)
    add_compile_options(
        $<$<CONFIG:Release>:/O2>
        $<$<CONFIG:Release>:/Oi>
        $<$<CONFIG:Release>:/Ot>
        $<$<CONFIG:Release>:/arch:AVX2>
        $<$<CONFIG:Release>:/GL>
        /MP
        /utf-8
        /EHsc
        /W3
        /D_CRT_SECURE_NO_WARNINGS
        /DNOMINMAX
        /DWIN32_LEAN_AND_MEAN
    )
    add_link_options($<$<CONFIG:Release>:/LTCG>)
endif()

set(IMGUI_DIR "${CMAKE_SOURCE_DIR}/third_party/imgui")

set(IMGUI_SOURCES
    "${IMGUI_DIR}/imgui.cpp"
    "${IMGUI_DIR}/imgui_draw.cpp"
    "${IMGUI_DIR}/imgui_tables.cpp"
    "${IMGUI_DIR}/imgui_widgets.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_win32.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_dx11.cpp"
)

set(APP_SOURCES
    src/main.cpp
    src/AudioEngine.cpp
    src/SoundSynth.cpp
    src/VfxRenderer.cpp
    src/ImageCache.cpp
    src/CoverArt.cpp
    src/AppState.cpp
    src/UiRenderer.cpp
    src/UpdateChecker.cpp
    assets/boomdeck.rc
)

add_executable(BoomDeck WIN32 ${APP_SOURCES} ${IMGUI_SOURCES})

target_include_directories(BoomDeck PRIVATE
    "${CMAKE_SOURCE_DIR}/src"
    "${IMGUI_DIR}"
    "${IMGUI_DIR}/backends"
    "${CMAKE_SOURCE_DIR}/third_party/miniaudio"
    "${CMAKE_SOURCE_DIR}/third_party/nlohmann"
    "${CMAKE_SOURCE_DIR}/third_party/stb"
)

target_link_libraries(BoomDeck PRIVATE
    d3d11
    d3dcompiler
    dxgi
    ole32
    shell32
    comdlg32
    uuid
    winmm
    dwmapi
    advapi32
    user32
    gdi32
    shlwapi
    mfplat
    mfreadwrite
    mfuuid
    winhttp
)

set_target_properties(BoomDeck PROPERTIES
    OUTPUT_NAME "BoomDeck"
    VS_DEBUGGER_WORKING_DIRECTORY "$<TARGET_FILE_DIR:BoomDeck>"
)
