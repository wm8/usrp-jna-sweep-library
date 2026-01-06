cmake_minimum_required(VERSION 3.30)
project(usrp_reader LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(usrp_reader main.cpp)
add_library(usrp-sweep SHARED
        usrp_sweep.cpp
        usrp_sweep.h
)

if(MSVC)
#    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
    target_compile_options(usrp-sweep PRIVATE /Zi /Od)
    target_link_options(usrp-sweep PRIVATE /DEBUG)
endif()

set(UHD_ROOT "C:/Program Files/UHD" CACHE PATH "Path to UHD install")



if(UNIX AND NOT APPLE)
    set_target_properties(usrp-sweep PROPERTIES POSITION_INDEPENDENT_CODE ON)
endif()

target_compile_definitions(usrp-sweep PRIVATE USRP_SWEEP_BUILD_DLL)
target_compile_definitions(usrp-sweep PRIVATE ADD_EXPORTS)
set_target_properties(usrp-sweep PROPERTIES
        PREFIX ""
        OUTPUT_NAME "usrp-sweep"
)
if(WIN32)
    # Экспортировать все public symbols (просто для прототипа)
    set_target_properties(usrp-sweep PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
endif()

# UHD вручную
target_include_directories(usrp_reader PRIVATE "${UHD_ROOT}/include")
target_link_directories(usrp_reader PRIVATE "${UHD_ROOT}/lib")
target_link_libraries(usrp_reader PRIVATE uhd)

target_compile_options(usrp-sweep PRIVATE
        $<$<CONFIG:Debug>:-O0 -g3 -ggdb -fno-omit-frame-pointer>
)

# На всякий случай: не даём линкеру “выпиливать” символы
target_link_options(usrp-sweep PRIVATE
        $<$<CONFIG:Debug>:-Wl,--no-undefined>
)

# Boost (нужен для headers UHD)
find_package(Boost REQUIRED)
target_link_libraries(usrp_reader PRIVATE Boost::boost)

find_package(FFTW3 CONFIG REQUIRED)

find_package(FFTW3f CONFIG REQUIRED)

if(TARGET FFTW3::fftw3f)
    target_link_libraries(usrp_reader PRIVATE FFTW3::fftw3f)
elseif(TARGET FFTW3f::fftw3f)
    target_link_libraries(usrp_reader PRIVATE FFTW3f::fftw3f)
else()
    message(FATAL_ERROR "FFTW float target not found (need fftw3f).")
endif()
