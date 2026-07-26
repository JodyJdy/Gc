cmake_minimum_required(VERSION 3.22.1)
project(Gc)

set(CMAKE_CXX_STANDARD 17)

add_executable(Gc main.cpp
        include/object.h include/type.h
        src/type.cpp
        src/object.cpp
)

