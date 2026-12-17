cmake_minimum_required(VERSION 3.18)
project("loader")

add_library(loader SHARED main.cpp)

target_link_libraries(loader log android EGL GLESv2 m)
