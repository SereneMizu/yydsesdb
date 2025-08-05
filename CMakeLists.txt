cmake_minimum_required(VERSION 3.16)
project(RMDB)

set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)

set(CMAKE_CXX_STANDARD 17)

# 默认使用O2优化
# set(CMAKE_CXX_FLAGS "-Wall -O2")
set(CMAKE_CXX_FLAGS "-Wall -O2 -g")

enable_testing()
add_subdirectory(src)
add_subdirectory(deps)
