cmake_minimum_required(VERSION 3.24)

project(
  omnibuf_unreal
  VERSION 0.1.0
  DESCRIPTION "Unreal Engine 5.3+ (C++20) plugin and headless test harness for OmniBuf"
  LANGUAGES CXX
)

option(OMNIBUF_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(OMNIBUF_UNREAL_BUILD_BENCH "Build standalone PeerUpdate benchmark executable" ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if(MSVC)
  set(OMNIBUF_WARN_FLAGS /W4)
else()
  set(OMNIBUF_WARN_FLAGS -Wall -Wextra -Werror)
endif()

set(OMNIBUF_SAN_FLAGS "")
if(OMNIBUF_ENABLE_SANITIZERS AND NOT MSVC)
  list(APPEND OMNIBUF_SAN_FLAGS -fsanitize=address,undefined -fno-omit-frame-pointer)
endif()

# Headless Unreal plugin runtime library backed by lightweight UE5 type shims.
# Strictly zero-dependency; never links libprotobuf or external runtime libraries.
add_library(
  omnibuf_unreal_runtime STATIC
  Source/OmniBuf/Private/OmniBufModule.cpp
  Source/OmniBuf/Private/OmniBufSaveGame.cpp
  Source/OmniBuf/Private/OmniBufBlueprintLibrary.cpp
)
target_include_directories(
  omnibuf_unreal_runtime
  PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/OmniBuf/Public"
    "${CMAKE_CURRENT_SOURCE_DIR}/Source/OmniBuf/ThirdParty/omnibuf/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/ue_shims"
)
target_compile_features(omnibuf_unreal_runtime PUBLIC cxx_std_20)
set_target_properties(omnibuf_unreal_runtime PROPERTIES CXX_EXTENSIONS OFF)
target_compile_options(omnibuf_unreal_runtime PRIVATE ${OMNIBUF_WARN_FLAGS} ${OMNIBUF_SAN_FLAGS})
if(OMNIBUF_ENABLE_SANITIZERS AND NOT MSVC)
  target_link_options(omnibuf_unreal_runtime PUBLIC ${OMNIBUF_SAN_FLAGS})
endif()

function(omnibuf_configure_target target_name)
  target_link_libraries(${target_name} PRIVATE omnibuf_unreal_runtime)
  target_compile_features(${target_name} PRIVATE cxx_std_20)
  set_target_properties(${target_name} PROPERTIES CXX_EXTENSIONS OFF)
  target_compile_options(${target_name} PRIVATE ${OMNIBUF_WARN_FLAGS} ${OMNIBUF_SAN_FLAGS})
  if(OMNIBUF_ENABLE_SANITIZERS AND NOT MSVC)
    target_link_options(${target_name} PRIVATE ${OMNIBUF_SAN_FLAGS})
  endif()
endfunction()

enable_testing()

# Unit test suite for UE adapters, SaveGame Opaque header-hopping, and Blueprint library.
add_executable(test_unreal_adapters tests/test_unreal_adapters.cpp)
omnibuf_configure_target(test_unreal_adapters)
add_test(NAME test_unreal_adapters COMMAND test_unreal_adapters)

# Targeted edge-case test suite for encoder/decoder/opaque/UTF-16/malformed wire paths.
add_executable(test_unreal_edge_cases tests/test_unreal_edge_cases.cpp)
omnibuf_configure_target(test_unreal_edge_cases)
add_test(NAME test_unreal_edge_cases COMMAND test_unreal_edge_cases)

# Cross-language conformance adapter (blind + Unreal struct tiers).
add_executable(conformance_unreal tests/conformance_unreal.cpp)
omnibuf_configure_target(conformance_unreal)

# Standalone PeerUpdate benchmark executable (compiled with -O3 -DNDEBUG).
if(OMNIBUF_UNREAL_BUILD_BENCH)
  add_executable(bench_unreal benchmarks/bench_unreal.cpp)
  omnibuf_configure_target(bench_unreal)
  if(NOT MSVC)
    target_compile_options(bench_unreal PRIVATE -O3 -DNDEBUG)
  endif()
  target_compile_definitions(
    bench_unreal
    PRIVATE OMNIBUF_BENCH_JSON_PATH="${CMAKE_CURRENT_SOURCE_DIR}/testdata/benchmarks.json"
  )

  # Optional official Google libprotobuf (google::protobuf::Message) benchmark peer.
  # Keeps the Unreal plugin 100% zero-dependency; links ONLY into bench_unreal.
  find_package(protobuf CONFIG QUIET)
  if(NOT protobuf_FOUND)
    find_package(Protobuf QUIET)
  endif()

  set(OMNIBUF_PB_PROTOC "")
  if(TARGET protobuf::protoc)
    set(OMNIBUF_PB_PROTOC "$<TARGET_FILE:protobuf::protoc>")
  elseif(Protobuf_PROTOC_EXECUTABLE)
    set(OMNIBUF_PB_PROTOC "${Protobuf_PROTOC_EXECUTABLE}")
  endif()

  if((protobuf_FOUND OR Protobuf_FOUND) AND OMNIBUF_PB_PROTOC AND TARGET protobuf::libprotobuf)
    set(OMNIBUF_PB_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/pb_gen")
    set(OMNIBUF_PB_PROTO_IN "${CMAKE_CURRENT_SOURCE_DIR}/benchmarks/peer.proto")
    set(OMNIBUF_PB_GEN_CC "${OMNIBUF_PB_GEN_DIR}/peer.pb.cc")
    set(OMNIBUF_PB_GEN_H "${OMNIBUF_PB_GEN_DIR}/peer.pb.h")

    add_custom_command(
      OUTPUT "${OMNIBUF_PB_GEN_CC}" "${OMNIBUF_PB_GEN_H}"
      COMMAND "${CMAKE_COMMAND}" -E make_directory "${OMNIBUF_PB_GEN_DIR}"
      COMMAND "${OMNIBUF_PB_PROTOC}"
        "--proto_path=${CMAKE_CURRENT_SOURCE_DIR}/benchmarks"
        "--cpp_out=${OMNIBUF_PB_GEN_DIR}"
        "${OMNIBUF_PB_PROTO_IN}"
      DEPENDS "${OMNIBUF_PB_PROTO_IN}"
      COMMENT "Generating official libprotobuf C++ benchmark source from benchmarks/peer.proto"
      VERBATIM
    )

    add_library(
      omnibuf_unreal_bench_libprotobuf STATIC
      benchmarks/libprotobuf_peer.cpp
      "${OMNIBUF_PB_GEN_CC}"
    )
    target_compile_features(omnibuf_unreal_bench_libprotobuf PRIVATE cxx_std_20)
    if(NOT MSVC)
      target_compile_options(omnibuf_unreal_bench_libprotobuf PRIVATE -O3 -DNDEBUG)
    endif()
    target_include_directories(omnibuf_unreal_bench_libprotobuf PRIVATE "${OMNIBUF_PB_GEN_DIR}")
    target_link_libraries(omnibuf_unreal_bench_libprotobuf PRIVATE protobuf::libprotobuf)

    target_link_libraries(bench_unreal PRIVATE omnibuf_unreal_bench_libprotobuf)
    target_compile_definitions(bench_unreal PRIVATE OMNIBUF_HAS_LIBPROTOBUF=1)
    message(STATUS "bench_unreal: enabling official Google libprotobuf peer comparison")
  else()
    message(STATUS "bench_unreal: libprotobuf not found; building without Protobuf (libprotobuf) peer")
  endif()
endif()
