/*
 * Copyright (c) 2025 mfg637
 * See LICENSE file for licensing details.
 */
#include <algorithm>
#include <cctype>
#include <iostream>
#include <optional>
#include <variant>

#include <Magick++.h>
#include <cxxopts.hpp>

#include "image_geometry.hpp"
#include "image_utils.hpp"
#include "logging.hpp"
#include "lqr_processing.hpp"

static Logger logger("main", std::optional<LoggingLevel>{});

using std::endl;
using std::string;

using Magick::Geometry;
using Magick::Image;

struct CommandLineArguments {
    string input_file;
    string output_file;
    int input_width;
    int input_height;
    string mask_file;
    bool sRGB;
    bool save8bit;
    size_t image_quality;
    ProcessingMode mode;
};

LoggingLevel parse_logging_level(const std::string& text) {
    static const std::map<std::string, LoggingLevel> level_map = {
        {"E", ERROR_L}, {"ERROR", ERROR_L}, {"W", WARNING_L}, {"WARNING", WARNING_L},
        {"I", INFO_L},  {"INFO", INFO_L},   {"D", DEBUG_L},   {"DEBUG", DEBUG_L}};

    std::string upper_text = text;
    std::transform(upper_text.begin(), upper_text.end(), upper_text.begin(),
                   [](unsigned char c) { return std::toupper(c); });

    auto it = level_map.find(upper_text);
    if (it != level_map.end()) {
        return it->second;
    } else {
        throw cxxopts::exceptions::parsing("Invalid value for loglevel: " + text);
    }
}

std::variant<CommandLineArguments, int> command_line_processing(int argc, char** argv) {
    cxxopts::Options options(argv[0], " - Liquid rescale (liblqr) image processing");

    options.add_options("Core")("i,input", "Input image file (required)",
                                cxxopts::value<std::string>())(
        "o,output", "Output image file (required)", cxxopts::value<std::string>())(
        "w,width", "Target width", cxxopts::value<int>())("h,height", "Target height",
                                                          cxxopts::value<int>());

    options.add_options("Modes") // Группировка режимов
        ("exact", "Exact size (only LQR rescale)", cxxopts::value<bool>())(
            "stretch", "Strerch image to fit aspect ratio", cxxopts::value<bool>())(
            "shrink", "Shrink image to fit aspect ratio", cxxopts::value<bool>())(
            "fit", "Strerch and downscale image to the target size", cxxopts::value<bool>());

    options.add_options("Optional")("m,mask", "Mask file (optional)",
                                    cxxopts::value<std::string>()->default_value(""))(
        "help", "Show help message")("srgb", "Save image as sRGB",
                                     cxxopts::value<bool>()->default_value("false"))(
        "q,quality", "Save image with given quality",
        cxxopts::value<size_t>()->default_value("90"))(
        "l,loglevel", "logging level (E, W, I, D or ERROR, WARNING, INFO, DEBUG)",
        cxxopts::value<std::string>()->default_value("W"))(
        "8bit", "Save as 8 bit per subpixel image",
        cxxopts::value<bool>()->default_value("false"))(
        "b,bias", "Mask bias factor", cxxopts::value<int>()->default_value("5000"));
    auto commandline_parsing_result = options.parse(argc, argv);

    if (commandline_parsing_result.count("help") || argc == 1) {
        std::cout << options.help() << "\n";
        std::cout << "\tMode \"exact\" takes width and height and performs LQR scale "
                  << "to fit exact size\n";
        std::cout << "\tMode \"stretch\" streches the image to fit aspect ratio "
                  << "that given as rational number represented by width and height "
                     "arguments."
                  << "\n";
        std::cout << "\tMode \"shrink\" shrinks the image to fit aspect ratio "
                  << "that given as rational number represented by width and "
                     "height arguments."
                  << "\n";
        std::cout << "\tMode \"fit\" streches the image to fit aspect ratio "
                  << "than scales image down to fit the given size.";
        return 0;
    }

    if (!commandline_parsing_result.count("input") ||
        !commandline_parsing_result.count("output") ||
        !commandline_parsing_result.count("width") ||
        !commandline_parsing_result.count("height")) {
        throw std::runtime_error("Required arguments is not set.");
    }

    LoggingLevel global_level =
        parse_logging_level(commandline_parsing_result["loglevel"].as<std::string>());
    LoggingManager& lm = LoggingManager::get_logging_manager();
    lm.set_global_logging_level(global_level);

    CommandLineArguments result;
    result.input_file = commandline_parsing_result["input"].as<std::string>();
    result.output_file = commandline_parsing_result["output"].as<std::string>();
    result.input_width = commandline_parsing_result["width"].as<int>();
    result.input_height = commandline_parsing_result["height"].as<int>();
    result.mask_file = commandline_parsing_result["mask"].as<std::string>();
    result.sRGB = commandline_parsing_result["srgb"].as<bool>();
    result.image_quality = commandline_parsing_result["quality"].as<size_t>();
    result.save8bit = commandline_parsing_result["8bit"].as<bool>();

    bias_factor = commandline_parsing_result["bias"].as<int>();

    int mode_count = commandline_parsing_result.count("exact") +
                     commandline_parsing_result.count("stretch") +
                     commandline_parsing_result.count("shrink") +
                     commandline_parsing_result.count("fit");

    if (mode_count != 1) {
        throw std::runtime_error("One processing mode must be choosen: "
                                 "--exact, --stretch, --shrink или --fit.");
    }

    logger.debug << "Input file: " << result.input_file << endl;
    logger.debug << "Output file: " << result.output_file << endl;
    logger.debug << "Width value: " << result.input_width << endl;
    logger.debug << "Height value: " << result.input_height << endl;
    if (result.mask_file.empty())
        logger.debug << "The mask file is not set." << endl;
    else
        logger.debug << "Mask file: " << result.mask_file << endl;
    logger.debug << "Save as sRGB: " << result.sRGB << endl;
    logger.debug << "Image quality: " << result.image_quality << endl;
    logger.debug << "Save as 8bit: " << result.save8bit << endl;

    if (commandline_parsing_result.count("exact")) {
        logger.debug << "Mode 1: Exact size." << std::endl;
        result.mode = EXACT;
    } else if (commandline_parsing_result.count("stretch")) {
        logger.debug << "Mode 2: Stretching canvas (by aspect ratio)." << std::endl;
        result.mode = STRETCH;
    } else if (commandline_parsing_result.count("shrink")) {
        logger.debug << "Mode 3: Shrinking canvas (by aspect ratio)." << std::endl;
        result.mode = SHRINK;
    } else {
        logger.debug << "Mode 4: downscaling." << std::endl;
        result.mode = FIT;
    }

    return result;
}

int run_application(const CommandLineArguments& cli_arguments) {
    Magick::InitializeMagick(nullptr);
    logger.debug << "Initializing ImageMagick." << endl;
    Image image;
    logger.info << "Reading input file..." << endl;
    image.read(cli_arguments.input_file);
    ImageSize source_image_size(image);
    Magick::ColorspaceType input_colorspace = image.colorSpace();
    logger.debug << "Done reading input file. Image initialized (" << source_image_size.width
                 << "x" << source_image_size.height << ")." << endl;

    ImageSize target_aspect_ratio(cli_arguments.input_width, cli_arguments.input_height);

    ImageSize target_size =
        calculate_lqr_target_size(cli_arguments.mode, source_image_size, target_aspect_ratio);

    logger.info << "Preparing to perform Liquid rescale" << endl;
    logger.debug << "Calling function perform_lqr_rescale()..." << endl;
    Image rescaled_image = perform_lqr_rescale(image, target_size.width, target_size.height,
                                               cli_arguments.mask_file);
    if (cli_arguments.mode == FIT) {
        logger.info << "Downscaling image (if needed)" << endl;
        Geometry downscale(cli_arguments.input_width, cli_arguments.input_height);
        downscale.greater(true);
        downscale.less(false);
        rescaled_image.resize(downscale);
    }
    logger.debug << "Exit from function perform_lqr_rescale()" << endl;
    Magick::ColorspaceType output_colorspace = input_colorspace;
    if (cli_arguments.sRGB)
        output_colorspace = Magick::sRGBColorspace;
    bool save_as_8bit =
        (cli_arguments.sRGB && cli_arguments.mode == FIT) || cli_arguments.save8bit;
    save_image(rescaled_image, cli_arguments.output_file, output_colorspace, save_as_8bit,
               cli_arguments.image_quality);

    return 0;
}

int main(int argc, char** argv) {
    try {
        auto command_line_result = command_line_processing(argc, argv);
        if (std::holds_alternative<int>(command_line_result))
            return std::get<int>(command_line_result);
        const CommandLineArguments cli_arguments =
            std::get<CommandLineArguments>(command_line_result);

        return run_application(cli_arguments);
    } catch (const cxxopts::exceptions::exception& e) {
        std::cerr << "Argument parsing error: " << e.what() << "\n";
        std::cerr << "User --help to see a list of arguments." << "\n";
        return 1;
    } catch (const Magick::Exception& error) {
        logger.error << "Magick++ exception: " << error.what() << endl;
        return 1;
    } catch (const std::runtime_error& error) {
        logger.error << "std::runtime_error: " << error.what() << endl;
        return 1;
    } catch (const std::exception& e) {
        logger.error << "Basic exception: " << e.what() << std::endl;
        return 1;
    }
}
