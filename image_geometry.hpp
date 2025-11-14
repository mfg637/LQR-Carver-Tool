#pragma once

#include <Magick++.h>

struct ImageSize {
    unsigned int width;
    unsigned int height;
    ImageSize(unsigned int width, unsigned int height);
    ImageSize(Magick::Image& image);
};

ImageSize stretch_to_aspect_ratio(ImageSize source_size, ImageSize rational_aspect_ratio);

ImageSize shrink_to_aspect_ratio(ImageSize source_size, ImageSize rational_aspect_ratio);
