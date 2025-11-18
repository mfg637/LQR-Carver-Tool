/*
 * Copyright (c) 2025 mfg637
 * See LICENSE file for licensing details.
 */
#pragma once

#include <Magick++.h>

#include "image_utils.hpp"

struct ImageSize {
    unsigned int width;
    unsigned int height;
    ImageSize() = default;
    ImageSize(unsigned int width, unsigned int height);
    ImageSize(Magick::Image& image);
};

ImageSize stretch_to_aspect_ratio(ImageSize source_size, ImageSize rational_aspect_ratio);

ImageSize shrink_to_aspect_ratio(ImageSize source_size, ImageSize rational_aspect_ratio);

ImageSize calculate_lqr_target_size(ProcessingMode mode, const ImageSize& source,
                                    const ImageSize& target_aspect);
