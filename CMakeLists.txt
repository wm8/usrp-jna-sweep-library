cmake_minimum_required(VERSION 3.30)
project(usrp_reader LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")
endif()

set(UHD_ROOT "C:/Program Files/UHD" CACHE PATH "Path to UHD install")

add_executable(usrp_reader main.cpp)

# UHD вручную
target_include_directories(usrp_reader PRIVATE "${UHD_ROOT}/include")
target_link_directories(usrp_reader PRIVATE "${UHD_ROOT}/lib")
target_link_libraries(usrp_reader PRIVATE uhd)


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
