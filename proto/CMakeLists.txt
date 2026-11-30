cmake_minimum_required(VERSION 3.25)
project(nem_proto LANGUAGES CXX)
# 段 1 の試作（docs/architecture-win.md「先に試作で確かめる賭け」）。今の src を土台にしない。
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded")
set(WV2 "${CMAKE_SOURCE_DIR}/../external/webview2-sdk/build/native")
add_executable(proto proto.cpp)
target_compile_options(proto PRIVATE /utf-8 /W3 /EHsc)
target_compile_definitions(proto PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_include_directories(proto PRIVATE "${WV2}/include")
target_link_libraries(proto PRIVATE "${WV2}/x64/WebView2LoaderStatic.lib" version shlwapi ole32 oleaut32
  d3d11 dxgi dcomp d2d1 user32 advapi32 winmm)

# B7（IME の保留）の試作。WebView2 は使わない。
add_executable(proto-ime WIN32 ime.cpp)
target_compile_options(proto-ime PRIVATE /utf-8 /W3 /EHsc)
target_compile_definitions(proto-ime PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(proto-ime PRIVATE ole32 oleaut32 uuid user32 d2d1 dwrite)
