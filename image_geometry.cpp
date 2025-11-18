/*
 * Copyright (c) 2025 mfg637
 * See LICENSE file for licensing details.
 */
#include "image_geometry.hpp"

ImageSize::ImageSize(unsigned int width, unsigned int height) {
    this->width = width;
    this->height = height;
}

ImageSize::ImageSize(Magick::Image& image) {
    this->width = image.columns();
    this->height = image.rows();
}

ImageSize stretch_to_aspect_ratio(ImageSize source_size, ImageSize rational_aspect_ratio) {
    double source_aspect_ratio = static_cast<double>(source_size.width) / source_size.height;
    double target_aspect_ratio =
        static_cast<double>(rational_aspect_ratio.width) / rational_aspect_ratio.height;
    double ratio_of_aspect_ratios = source_aspect_ratio / target_aspect_ratio;
    if (ratio_of_aspect_ratios == 1.0)
        return source_size;
    else if (ratio_of_aspect_ratios > 1.0) {
        unsigned int new_height = std::round(source_size.width / target_aspect_ratio);
        return ImageSize(source_size.width, new_height);
    } else {
        unsigned int new_width = std::round(source_size.height * target_aspect_ratio);
        return ImageSize(new_width, source_size.height);
    }
}

ImageSize shrink_to_aspect_ratio(ImageSize source_size, ImageSize rational_aspect_ratio) {
    double source_aspect_ratio = static_cast<double>(source_size.width) / source_size.height;
    double target_aspect_ratio =
        static_cast<double>(rational_aspect_ratio.width) / rational_aspect_ratio.height;
    double ratio_of_aspect_ratios = source_aspect_ratio / target_aspect_ratio;
    if (ratio_of_aspect_ratios == 1.0)
        return source_size;
    else if (ratio_of_aspect_ratios > 1.0) {
        unsigned int new_width = std::round(source_size.height * target_aspect_ratio);
        return ImageSize(new_width, source_size.height);
    } else {
        unsigned int new_height = std::round(source_size.width / target_aspect_ratio);
        return ImageSize(source_size.width, new_height);
    }
}

ImageSize calculate_lqr_target_size(ProcessingMode mode, const ImageSize& source,
                                    const ImageSize& target_aspect) {
    ImageSize target_size;
    switch (mode) {
    case EXACT:
        return target_aspect;
    case STRETCH:
    case FIT:
        target_size = stretch_to_aspect_ratio(source, target_aspect);
        break;
    case SHRINK:
        target_size = shrink_to_aspect_ratio(source, target_aspect);
        break;
    }
    return target_size;
}
