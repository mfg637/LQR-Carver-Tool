/*
 * Copyright (c) 2025 mfg637
 * See LICENSE file for licensing details.
 */
#pragma once

#include <optional>
#include <string>

#include <Magick++.h>

void save_image(Magick::Image& image, const std::string& output_path,
                std::optional<Magick::ColorspaceType> colorspace,
                std::optional<bool> save_at_8bit, std::optional<size_t> quality);

enum ProcessingMode { EXACT, STRETCH, SHRINK, FIT };
