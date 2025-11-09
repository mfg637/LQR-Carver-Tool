#!/bin/sh
g++ -o lqr_carver_tool lqr_carver_tool.cpp lqr_processing.cpp \
    $(Magick++-config --cppflags --cxxflags --ldflags --libs)\
    $(pkg-config --cflags --libs lqr-1)
