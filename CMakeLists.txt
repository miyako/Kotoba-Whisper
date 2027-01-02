cmake_minimum_required(VERSION 3.24...3.31)
cmake_policy(SET CMP0091 NEW)
project(KotobaWhisper LANGUAGES C CXX VERSION 21.0.2)

include(FetchContent)
include(CTest)
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
set(CMAKE_POLICY_DEFAULT_CMP0067 NEW)
set(CMAKE_POLICY_DEFAULT_CMP0091 NEW)

option(KOTOBA_BUILD_TESTS "Build native tests" ON)
# Pinned CTranslate2 release; it exposes no version macro, so the pin is echoed
# into the build for `backends`, `check` and `doctor` diagnostics.
set(KOTOBA_CT2_VERSION "4.8.4")
option(KOTOBA_ENABLE_MICROPHONE "Enable microphone capture through miniaudio" ON)

# ---------------------------------------------------------------------------
# Pinned third-party dependencies (configure-time FetchContent from immutable
# commits; nothing is downloaded while compiling and no Python is needed at
# runtime).
# ---------------------------------------------------------------------------
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_CLI OFF CACHE BOOL "" FORCE)
set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WITH_MKL OFF CACHE BOOL "" FORCE)
set(WITH_DNNL OFF CACHE BOOL "" FORCE)
set(WITH_CUDA OFF CACHE BOOL "" FORCE)
set(WITH_CUDNN OFF CACHE BOOL "" FORCE)
set(WITH_HIP OFF CACHE BOOL "" FORCE)
set(WITH_FLASH_ATTN OFF CACHE BOOL "" FORCE)
set(WITH_TENSOR_PARALLEL OFF CACHE BOOL "" FORCE)
set(OPENMP_RUNTIME NONE CACHE STRING "" FORCE)
set(JSONCPP_WITH_TESTS OFF CACHE BOOL "" FORCE)
set(JSONCPP_WITH_POST_BUILD_UNITTEST OFF CACHE BOOL "" FORCE)
set(JSONCPP_WITH_PKGCONFIG_SUPPORT OFF CACHE BOOL "" FORCE)
set(JSONCPP_STATIC_WINDOWS_RUNTIME ON CACHE BOOL "" FORCE)
set(CPUINFO_RUNTIME_TYPE static CACHE STRING "" FORCE)
set(BUILD_OBJECT_LIBS OFF CACHE BOOL "" FORCE)

if(APPLE)
  set(CMAKE_OSX_DEPLOYMENT_TARGET 13.0 CACHE STRING "" FORCE)
  set(WITH_ACCELERATE ON CACHE BOOL "" FORCE)
  set(WITH_RUY OFF CACHE BOOL "" FORCE)
else()
  set(WITH_ACCELERATE OFF CACHE BOOL "" FORCE)
  set(WITH_RUY ON CACHE BOOL "" FORCE)
endif()

# MSVC ARM64 relies on upstream's portable kernels; the ISA-dispatch paths are
# x86-only and their forged GCC architecture macros break the ARM64 build.
if(MSVC AND CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|arm64|aarch64)$")
  set(ENABLE_CPU_DISPATCH OFF CACHE BOOL "" FORCE)
else()
  set(ENABLE_CPU_DISPATCH ON CACHE BOOL "" FORCE)
endif()

# CTranslate2 selects its CPU kernel set from CMAKE_SYSTEM_PROCESSOR, which stays
# on the build host architecture while CMake cross-builds the other macOS slice.
# Pin it to the requested slice so an x86_64 build does not compile NEON kernels.
# project() leaves a normal variable that shadows the cache, so both are set.
if(APPLE AND CMAKE_OSX_ARCHITECTURES)
  if(CMAKE_OSX_ARCHITECTURES MATCHES "x86_64")
    set(KOTOBA_SLICE_ARCH x86_64)
  elseif(CMAKE_OSX_ARCHITECTURES MATCHES "arm64")
    set(KOTOBA_SLICE_ARCH arm64)
  endif()
  if(KOTOBA_SLICE_ARCH)
    set(CMAKE_SYSTEM_PROCESSOR ${KOTOBA_SLICE_ARCH} CACHE STRING "Slice architecture" FORCE)
    set(CMAKE_SYSTEM_PROCESSOR ${KOTOBA_SLICE_ARCH})
  endif()
endif()
FetchContent_Declare(ctranslate2
  GIT_REPOSITORY https://github.com/OpenNMT/CTranslate2.git
  GIT_TAG 5de572ef60b67a0276c5989ee73d0072808ff4c3 # 4.8.4
  GIT_SUBMODULES third_party/cpu_features third_party/ruy third_party/spdlog
  GIT_SUBMODULES_RECURSE TRUE
  PATCH_COMMAND "${Python3_EXECUTABLE}"
    "${CMAKE_CURRENT_SOURCE_DIR}/scripts/prepare-dependency.py" ct2 <SOURCE_DIR>)
FetchContent_Declare(jsoncpp
  GIT_REPOSITORY https://github.com/open-source-parsers/jsoncpp.git
  GIT_TAG 89e2973c754a9c02a49974d839779b151e95afd6)
FetchContent_MakeAvailable(ctranslate2 jsoncpp)

add_library(kotoba_jsoncpp ALIAS jsoncpp_static)

# ---------------------------------------------------------------------------
# Internal static libraries (DESIGN.md section 9.5)
# ---------------------------------------------------------------------------
add_library(kotoba_core STATIC
  Sources/core/error.cpp
  Sources/core/sha256.cpp
  Sources/core/text.cpp
  Sources/core/log.cpp
  Sources/platform/executable.cpp)
target_include_directories(kotoba_core PUBLIC include)

add_library(kotoba_protocol STATIC
  Sources/protocol/event_writer.cpp
  Sources/protocol/command_reader.cpp)
target_link_libraries(kotoba_protocol PUBLIC kotoba_core kotoba_jsoncpp)

add_library(kotoba_audio STATIC
  Sources/audio/wav_decoder.cpp
  Sources/audio/resampler.cpp
  Sources/audio/vad.cpp
  Sources/audio/segmenter.cpp)
target_link_libraries(kotoba_audio PUBLIC kotoba_core)
if(KOTOBA_ENABLE_MICROPHONE)
  target_sources(kotoba_audio PRIVATE Sources/platform/capture.cpp)
  target_include_directories(kotoba_audio PRIVATE third_party/miniaudio)
  target_compile_definitions(kotoba_audio PRIVATE KOTOBA_ENABLE_MICROPHONE=1)
  if(APPLE)
    target_link_libraries(kotoba_audio PRIVATE
      "-framework CoreFoundation" "-framework CoreAudio"
      "-framework AudioToolbox" "-framework AudioUnit")
  elseif(WIN32)
    target_link_libraries(kotoba_audio PRIVATE ole32)
  endif()
endif()

add_library(kotoba_model STATIC
  Sources/model/manifest.cpp
  Sources/model/validator.cpp
  Sources/model/discovery.cpp)
target_link_libraries(kotoba_model PUBLIC kotoba_core kotoba_jsoncpp)

add_library(kotoba_inference STATIC
  Sources/whisper/mel.cpp
  Sources/whisper/tokens.cpp
  Sources/inference/engine.cpp)
# Only the inference target sees the CTranslate2 headers.
target_link_libraries(kotoba_inference PUBLIC kotoba_core kotoba_audio kotoba_model)
target_link_libraries(kotoba_inference PRIVATE ctranslate2)
target_compile_definitions(kotoba_inference PRIVATE
  KOTOBA_CT2_VERSION="${KOTOBA_CT2_VERSION}")
target_include_directories(kotoba_inference PRIVATE "${ctranslate2_SOURCE_DIR}/include")

add_library(kotoba_cli STATIC
  Sources/cli/application.cpp
  Sources/cli/options.cpp
  Sources/cli/output.cpp
  Sources/cli/models.cpp
  Sources/cli/transcribe.cpp
  Sources/cli/serve.cpp)
target_link_libraries(kotoba_cli PUBLIC
  kotoba_core kotoba_protocol kotoba_audio kotoba_model kotoba_inference)
target_include_directories(kotoba_cli PUBLIC Sources/cli)
target_compile_definitions(kotoba_cli PUBLIC
  KOTOBA_CLI_VERSION="${PROJECT_VERSION}")

add_executable(kotoba-cli Sources/cli/main.cpp)
target_link_libraries(kotoba-cli PRIVATE kotoba_cli)

if(MSVC)
  foreach(target kotoba_core kotoba_protocol kotoba_audio kotoba_model kotoba_inference
                 kotoba_cli kotoba-cli)
    target_compile_options(${target} PRIVATE /utf-8 /Zc:__cplusplus /EHsc /W3)
    target_compile_definitions(${target} PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS WIN32_LEAN_AND_MEAN)
  endforeach()
  target_link_libraries(kotoba-cli PRIVATE ws2_32)
else()
  foreach(target kotoba_core kotoba_protocol kotoba_audio kotoba_model kotoba_inference
                 kotoba_cli kotoba-cli)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wno-unused-parameter)
  endforeach()
endif()

install(TARGETS kotoba-cli RUNTIME DESTINATION bin COMPONENT cli)

if(BUILD_TESTING AND KOTOBA_BUILD_TESTS)
  add_executable(kotoba-native-tests tests/native/native_tests.cpp)
  target_link_libraries(kotoba-native-tests PRIVATE kotoba_cli)
  target_include_directories(kotoba-native-tests PRIVATE tests/native)
  add_test(NAME kotoba-native COMMAND kotoba-native-tests)
  set_tests_properties(kotoba-native PROPERTIES TIMEOUT 120)
endif()
