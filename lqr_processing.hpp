#pragma once
#include <iostream>
#include <optional>

#include <Magick++.h>
#include <lqr.h> // Библиотека liblqr

using std::cerr;
using std::endl;
using std::string;
using std::vector;

using Magick::Geometry;
using Magick::Image;

using NATIVE_PIXEL_TYPE = guint16;
const Magick::StorageType IMAGICK_PIXEL_TYPE = Magick::ShortPixel;
const LqrColDepth LQR_PIXEL_TYPE = LQR_COLDEPTH_16I;
const string PIXEL_TYPE_STRING("int16");

// Константа смещения, рекомендованная в документации lqr (от 100 до 10000)
const int BIAS_FACTOR = 5000;

struct ImageChannels {
    int count;
    string type;
    ImageChannels(int count, string type) {
        this->count = count;
        this->type = type;
    }
};

ImageChannels calc_image_channels(Image& image);

vector<NATIVE_PIXEL_TYPE> image_to_array(Image& image);

Image perform_lqr_rescale(Image& image, int target_width, int target_height,
                          const std::optional<string>& mask_path);

void load_image_from_carver(Image& result_image, LqrCarver* carver, size_t final_w,
                            size_t final_h, ImageChannels channels);
