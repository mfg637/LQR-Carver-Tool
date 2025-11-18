/*
 * Copyright (c) 2025 mfg637
 * See LICENSE file for licensing details.
 */
#include "lqr_processing.hpp"
#include "lqr/lqr_base.h"

#include "logging.hpp"
#include <optional>

static Logger logger("lqr_processing", std::optional<LoggingLevel>{});

ImageChannels calc_image_channels(Image& image) {
    logger.debug << "Detetmining image channels..." << endl;
    int image_channels = image.alpha() ? 4 : 3;
    if (image.channels() > 4) {
        logger.warning << "Image have more than 4 channels. Force convert to 3 (RGB)." << endl;
        image_channels = 3;
    }

    logger.debug << "Image channels count: " << image_channels << endl;
    string map_type = (image_channels == 4) ? "RGBA" : "RGB";

    return ImageChannels(image_channels, map_type);
}

vector<NATIVE_PIXEL_TYPE> image_to_array(Image& image) {
    ImageChannels channels = calc_image_channels(image);

    size_t image_buffer_size = image.columns() * image.rows() * channels.count;
    logger.debug << "Expected image buffer length (not counting type size "
                 << PIXEL_TYPE_STRING << "): " << image_buffer_size << endl;
    vector<NATIVE_PIXEL_TYPE> image_buffer(image_buffer_size);

    logger.debug << "Loading image buffer (" << PIXEL_TYPE_STRING
                 << ") with channels type: " << channels.type << endl;
    image.write(0, 0, image.columns(), image.rows(), channels.type, IMAGICK_PIXEL_TYPE,
                image_buffer.data());

    return image_buffer;
}

void load_image_from_carver(Image& result_image, LqrCarver* carver, size_t final_w,
                            size_t final_h, ImageChannels channels) {
    size_t expected_total_pixels = final_w * final_h;
    size_t expected_size = expected_total_pixels * channels.count;

    logger.debug << "LqrCarver is loading pixel data into " << PIXEL_TYPE_STRING
                 << " buffer. Expected size: " << final_w << "x" << final_h << " ("
                 << expected_size << " subpixels)" << endl;

    vector<NATIVE_PIXEL_TYPE> result_buffer(expected_size);

    gint x_coord{}, y_coord{};
    NATIVE_PIXEL_TYPE* packet;
    size_t current_subpixel_offset{0}, subpixels_count{0}; // Наш индекс в result_buffer

    logger.debug << "Starting while loop..." << endl;
    while (lqr_carver_scan_ext(carver, &x_coord, &y_coord, (void**)&packet)) {
        if (subpixels_count == 0) {
            logger.debug << "Copying the first pixels: (" << x_coord << ", " << y_coord
                         << ") with " << channels.count << " channels." << endl;
        }
        current_subpixel_offset = (y_coord * final_w + x_coord) * channels.count;

        for (int i = 0; i < channels.count; ++i) {
            if (current_subpixel_offset + i < expected_size) {
                result_buffer[current_subpixel_offset + i] = packet[i];
                subpixels_count++;
            } else {
                logger.warning << "LqrCarver is trying to write data out of boundaries of "
                                  "result_buffer's length. Interrupting!"
                               << endl;
                break;
            }
        }
    }

    size_t actual_subpixels_read = subpixels_count;
    if (actual_subpixels_read < expected_size) {
        logger.warning << "Expected " << expected_size << " subpixels, but actually read "
                       << actual_subpixels_read
                       << ". It may be the symptom of a bug in lqr_carver_resize() function."
                       << endl;
    } else {
        logger.debug << "Scanning is done. Read " << actual_subpixels_read << " subpixels."
                     << endl;
    }

    logger.debug << "Creating resulting Magick++ Image object" << endl;

    logger.debug << "Loading data from " << PIXEL_TYPE_STRING << " buffer" << endl;
    result_image.read(final_w, final_h, channels.type, IMAGICK_PIXEL_TYPE,
                      result_buffer.data());
    logger.info << "Liquid rescale is done." << endl;
}

Image perform_lqr_rescale(Image& image, int target_width, int target_height,
                          const std::optional<string>& mask_path) {
    logger.debug << "Enter the fuction perform_lqr_rescale()." << endl;
    logger.debug << "Bias factor is: " << bias_factor << endl;

    Image mask_img;

    vector<NATIVE_PIXEL_TYPE> image_buffer = image_to_array(image);

    ImageChannels channels = calc_image_channels(image);
    logger.debug << "LqrCarver object initialisation..." << endl;
    LqrCarver* carver = lqr_carver_new_ext(image_buffer.data(), (int)image.columns(),
                                           (int)image.rows(), channels.count, LQR_PIXEL_TYPE);

    if (!carver) {
        throw std::runtime_error("Failed to init LqrCarver object.");
    } else {
        logger.debug << "LqrCarver object created." << endl;
    }

    // Warning: this call is important. Do not delete.
    // Otherwise, segmentation fault will happened.
    lqr_carver_set_preserve_input_image(carver);
    logger.debug << "lqr_carver_set_preserve_input_image() was called." << endl;

    lqr_carver_init(carver, 0, 0.0);

    if (mask_path) {
        const string& path = *mask_path;
        if (!path.empty()) {
            logger.info << "Applying the mask" << endl;
            logger.debug << "Reading the mask..." << endl;
            mask_img.read(path);
            logger.debug << "Mask file is readed" << endl;

            if (mask_img.columns() != image.columns() || mask_img.rows() != image.rows()) {
                logger.warning
                    << "Mask size is not matching the image size. Performing mask resize...."
                    << endl;
                mask_img.resize(Geometry(image.columns(), image.rows()));
            }
            // mask_img.magick("PNG"); // Check if mask size is PNG

            int mask_channels = 3;
            size_t mask_size = image.columns() * image.rows() * mask_channels;
            vector<guchar> mask_buffer(mask_size);
            logger.debug << "Loading mask pixels (RGB, 8 bit per channel) in mask buffer. "
                            "Buffer length: "
                         << mask_size << endl;
            mask_img.write(0, 0, image.columns(), image.rows(), "RGB", Magick::CharPixel,
                           mask_buffer.data());

            logger.debug << "Applying bias from mask" << endl;
            LqrRetVal status = lqr_carver_bias_add_rgb(carver, mask_buffer.data(), bias_factor,
                                                       mask_channels);

            if (status != LQR_OK) {
                logger.error << "Bias addition error. Error code: " << status << endl;
            } else {
                logger.info << "Mask sucessfully aplied with bias: " << bias_factor << endl;
            }
        }
    }

    logger.info << "Performing liquid rescale. Target size: " << target_width << "x"
                << target_height << endl;
    lqr_carver_resize(carver, target_width, target_height);

    size_t final_w = lqr_carver_get_width(carver);
    size_t final_h = lqr_carver_get_height(carver);

    logger.debug << "Resetting Carver object (calling lqr_carver_scan_reset)" << endl;
    lqr_carver_scan_reset(carver);

    logger.debug << "Reading rescaling result into temporary buffer" << endl;
    Image result_image(Geometry(final_w, final_h), Magick::Color("black"));
    load_image_from_carver(result_image, carver, final_w, final_h, channels);

    logger.debug << "Releasing LqrCarver..." << endl;
    lqr_carver_destroy(carver);
    logger.debug << "Cleanup is done." << endl;

    return result_image;
}
