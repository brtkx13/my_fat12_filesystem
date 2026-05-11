cmake_minimum_required(VERSION 3.29)
project(fat12 C)

set(CMAKE_C_STANDARD 99)

add_executable(fat12 main.c
        file_reader.h
        file_reader.c)
