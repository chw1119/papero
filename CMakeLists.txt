cmake_minimum_required(VERSION 3.16)
project(papero CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_CXX_FLAGS_RELEASE "-O2")

# Single-header dependencies are fetched at configure time (not vendored in git)
# to keep the repository small. Requires network access on first build.
set(TP ${CMAKE_SOURCE_DIR}/third_party)
if(NOT EXISTS ${TP}/httplib.h)
  message(STATUS "Downloading cpp-httplib ...")
  file(DOWNLOAD
    https://raw.githubusercontent.com/yhirose/cpp-httplib/v0.15.3/httplib.h
    ${TP}/httplib.h SHOW_PROGRESS STATUS dl1)
endif()
if(NOT EXISTS ${TP}/nlohmann/json.hpp)
  message(STATUS "Downloading nlohmann/json ...")
  file(DOWNLOAD
    https://raw.githubusercontent.com/nlohmann/json/v3.11.3/single_include/nlohmann/json.hpp
    ${TP}/nlohmann/json.hpp SHOW_PROGRESS STATUS dl2)
endif()

add_executable(papero src/main.cpp)

target_include_directories(papero PRIVATE
  ${CMAKE_SOURCE_DIR}/third_party
  ${CMAKE_SOURCE_DIR}/src)

find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)

# RocksDB is installed via the system package manager (librocksdb-dev).
find_library(ROCKSDB_LIB rocksdb REQUIRED)

target_link_libraries(papero PRIVATE
  ${ROCKSDB_LIB}
  OpenSSL::Crypto
  Threads::Threads)
