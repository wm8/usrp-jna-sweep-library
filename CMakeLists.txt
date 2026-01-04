cmake_minimum_required(VERSION 3.30)
project(usrp_reader)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(UHD REQUIRED)

add_executable(usrp_reader main.cpp)

target_include_directories(usrp_reader PRIVATE ${UHD_INCLUDE_DIRS})
target_link_libraries(usrp_reader PRIVATE ${UHD_LIBRARIES})

