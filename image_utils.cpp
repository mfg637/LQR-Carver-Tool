/*
 * Copyright (c) 2025 mfg637
 * See LICENSE file for licensing details.
 */
#include "image_utils.hpp"

#include "logging.hpp"

static Logger logger("image_utils", std::optional<LoggingLevel>{});

void save_image(Magick::Image& image, const std::string& output_path,
                std::optional<Magick::ColorspaceType> colorspace,
                std::optional<bool> save_at_8bit, std::optional<size_t> quality) {
    if (colorspace.has_value())
        image.colorSpace(colorspace.value());
    bool convert_to_8bit = save_at_8bit.value_or(false);
    if (convert_to_8bit)
        image.depth(8);
    size_t image_quality = quality.value_or(90);
    image.quality(image_quality);
    logger.info << "Saving image..." << std::endl;
    image.write(output_path);

    logger.info << "Saving is done: " << output_path << " (" << image.columns() << "x"
                << image.rows() << ")" << std::endl;
}
