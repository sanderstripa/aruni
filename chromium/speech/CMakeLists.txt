cmake_minimum_required(VERSION 3.24)
project(AruniHomeSpeech LANGUAGES C CXX)

include(FetchContent)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
set(GGML_CUDA OFF CACHE BOOL "" FORCE)
set(GGML_VULKAN OFF CACHE BOOL "" FORCE)
foreach(extension SSE42 AVX AVX2 AVX_VNNI BMI2 FMA F16C AVX512 AVX512_VBMI AVX512_VNNI AVX512_BF16)
  set(GGML_${extension} OFF CACHE BOOL "" FORCE)
endforeach()

FetchContent_Declare(whisper
  GIT_REPOSITORY https://github.com/ggml-org/whisper.cpp.git
  GIT_TAG 4979e04f5dcaccb36057e059bbaed8a2f5288315
  GIT_SHALLOW FALSE
)
FetchContent_MakeAvailable(whisper)

add_library(aruni_home_speech SHARED home_speech_win.cc)
target_compile_definitions(aruni_home_speech PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(aruni_home_speech PRIVATE whisper bcrypt winmm)
