cmake_minimum_required(VERSION 3.10)

project(lqr_carver_tool LANGUAGES CXX) 

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

find_program(MAGICK_CONFIG_EXECUTABLE Magick++-config)

if(NOT MAGICK_CONFIG_EXECUTABLE)
    message(FATAL_ERROR "Magick++-config executable not found. Please ensure ImageMagick is installed and in your PATH.")
endif()
find_package(PkgConfig REQUIRED)

execute_process(
    COMMAND ${MAGICK_CONFIG_EXECUTABLE} --cppflags
    OUTPUT_VARIABLE IMAGEMAGICK_CPPFLAGS_RAW
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

string(REPLACE " " ";" IMAGEMAGICK_CPPFLAGS ${IMAGEMAGICK_CPPFLAGS_RAW})

execute_process(
    COMMAND ${MAGICK_CONFIG_EXECUTABLE} --ldflags --libs
    OUTPUT_VARIABLE IMAGEMAGICK_LINKER_FLAGS_RAW
    OUTPUT_STRIP_TRAILING_WHITESPACE
)

string(REPLACE "\n" " " IMAGEMAGICK_LINKER_FLAGS_TEMP ${IMAGEMAGICK_LINKER_FLAGS_RAW})
string(REPLACE " " ";" IMAGEMAGICK_LINKER_FLAGS ${IMAGEMAGICK_LINKER_FLAGS_TEMP})

pkg_check_modules(LQR REQUIRED lqr-1) 

# debug messages
#message(STATUS "IMAGEMAGICK_CPPFLAGS (Includes): ${IMAGEMAGICK_CPPFLAGS}")
#message(STATUS "IMAGEMAGICK_LINKER_FLAGS (Libs): ${IMAGEMAGICK_LINKER_FLAGS}")

add_executable(lqr_carver_tool 
    lqr_carver_tool.cpp
    lqr_processing.cpp
    logging.cpp
    image_geometry.cpp
    image_utils.cpp
)

target_compile_options(lqr_carver_tool 
    PRIVATE
        ${IMAGEMAGICK_CPPFLAGS}
        ${LQR_CFLAGS}
)

target_link_libraries(lqr_carver_tool 
    PRIVATE 
        ${IMAGEMAGICK_LINKER_FLAGS}
        ${LQR_LDFLAGS}
        ${LQR_LIBRARIES}
)

target_include_directories(lqr_carver_tool 
    PRIVATE 
        ${LQR_INCLUDE_DIRS}
)
