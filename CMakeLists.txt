cmake_minimum_required(VERSION 3.16.1)
project(Gc)

set(CMAKE_CXX_STANDARD 17)

file(GLOB SRC_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/src/*.cpp"
)
file(GLOB INCLUDE_FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/include/*.h"
)

find_package(Threads REQUIRED)

add_executable(Gc main.cpp ${SRC_FILES} ${INCLUDE_FILES}
        include/queue.h
)
target_include_directories(Gc PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(Gc PRIVATE Threads::Threads)
