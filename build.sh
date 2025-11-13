#!/bin/sh
mkdir -p build
cd build
#g++ -std=c++17 -o lqr_carver_tool lqr_carver_tool.cpp lqr_processing.cpp \
#    $(Magick++-config --cppflags --cxxflags --ldflags --libs)\
#    $(pkg-config --cflags --libs lqr-1)
cmake ..
make -j$(nproc)
