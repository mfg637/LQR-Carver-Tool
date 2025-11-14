#include <Magick++.h>
#include <cxxopts.hpp>
#include <iostream>
#include <variant>

#include "lqr_processing.hpp"

#include "logging.hpp"
#include <optional>

static Logger logger("main", std::optional<LoggingLevel>{});

using std::endl;
using std::string;

using Magick::Geometry;
using Magick::Image;

struct ImageSize {
    unsigned int width;
    unsigned int height;
    ImageSize(unsigned int width, unsigned int height) {
        this->width = width;
        this->height = height;
    }
    ImageSize(Image& image) {
        this->width = image.columns();
        this->height = image.rows();
    }
};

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

void save_image(Image& image, const string& output_path,
                std::optional<Magick::ColorspaceType> colorspace,
                std::optional<bool> save_at_8bit, std::optional<size_t> quality) {
    if (colorspace.has_value())
        image.colorSpace(colorspace.value());
    bool convert_to_8bit = save_at_8bit.value_or(false);
    if (convert_to_8bit)
        image.depth(8);
    size_t image_quality = quality.value_or(90);
    image.quality(image_quality);
    logger.info << "Saving image..." << endl;
    image.write(output_path);

    logger.info << "Saving is done: " << output_path << " (" << image.columns() << "x"
                << image.rows() << ")" << "\n";
}

enum ProcessingMode { EXACT, STRETCH, SHRINK, FIT };

struct CommandLineArguments {
    string input_file;
    string output_file;
    int input_width;
    int input_height;
    string mask_file;
    bool sRGB;
    size_t image_quality;
    ProcessingMode mode;
};

LoggingLevel cxxopts_logging_parser(const std::string& arg) {
    if (arg == "E" || arg == "ERROR") {
        return ERROR_L;
    }
    if (arg == "W" || arg == "WARNING") {
        return WARNING_L;
    }
    if (arg == "I" || arg == "INFO") {
        return INFO_L;
    }
    if (arg == "D" || arg == "DEBUG") {
        return DEBUG_L;
    }

    throw cxxopts::exceptions::parsing("Invalid loglevel value: " + arg +
                                       ". Expected E, W, I, D or full name.");
}

LoggingLevel parse_logging_level(const std::string& text) {
    LoggingLevel result;
    if (text == "E" || text == "ERROR") {
        result = ERROR_L;
    } else if (text == "W" || text == "WARNING") {
        result = WARNING_L;
    } else if (text == "I" || text == "INFO") {
        result = INFO_L;
    } else if (text == "D" || text == "DEBUG") {
        result = DEBUG_L;
    } else {
        throw cxxopts::exceptions::parsing("Invalid value for loglevel: " + text);
    }

    return result;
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
        cxxopts::value<std::string>()->default_value("W"));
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

    int mode_count = 0;
    if (commandline_parsing_result.count("exact"))
        mode_count++;
    if (commandline_parsing_result.count("stretch"))
        mode_count++;
    if (commandline_parsing_result.count("shrink"))
        mode_count++;
    if (commandline_parsing_result.count("fit"))
        mode_count++;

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

    if (commandline_parsing_result.count("exact")) {
        logger.debug << "Mode 1: Exact size." << std::endl;
        result.mode = EXACT;
    } else if (commandline_parsing_result.count("stretch")) {
        logger.debug << "Mode 2: Stretching canvas (by aspect ratio)." << std::endl;
        result.mode = STRETCH;
    } else if (commandline_parsing_result.count("shrink")) {
        logger.debug << "Mode 3: Shrinking canvas (by aspect ratio)." << std::endl;
        result.mode = SHRINK;
    } else if (commandline_parsing_result.count("fit")) {
        logger.debug << "Mode 4: downscaling." << std::endl;
        result.mode = FIT;
    }

    return result;
}

int main(int argc, char** argv) {
    try {
        auto command_line_result = command_line_processing(argc, argv);
        if (std::holds_alternative<int>(command_line_result))
            return std::get<int>(command_line_result);
        const CommandLineArguments cli_arguments =
            std::get<CommandLineArguments>(command_line_result);

        unsigned int target_width{}, target_height{};
        bool fit = false;

        Magick::InitializeMagick(nullptr);
        logger.debug << "Initializing ImageMagick." << endl;
        Image image;
        logger.info << "Reading input file..." << endl;
        image.read(cli_arguments.input_file);
        ImageSize source_image_size(image);
        Magick::ColorspaceType input_colorspace = image.colorSpace();
        logger.debug << "Done reading input file. Image initialized ("
                     << source_image_size.width << "x" << source_image_size.height << ")."
                     << endl;

        ImageSize target_aspect_ratio(cli_arguments.input_width, cli_arguments.input_height);
        std::optional<ImageSize> target_size;

        switch (cli_arguments.mode) {
        case EXACT:
            target_width = cli_arguments.input_width;
            target_height = cli_arguments.input_height;
            break;
        case STRETCH:
            target_size = stretch_to_aspect_ratio(source_image_size, target_aspect_ratio);
            target_width = target_size->width;
            target_height = target_size->height;
            break;
        case SHRINK:
            target_size = shrink_to_aspect_ratio(source_image_size, target_aspect_ratio);
            target_width = target_size->width;
            target_height = target_size->height;
            break;
        case FIT:
            target_size = stretch_to_aspect_ratio(source_image_size, target_aspect_ratio);
            target_width = target_size->width;
            target_height = target_size->height;
            fit = true;
            break;
        }

        logger.info << "Preparing to perform Liquid rescale" << endl;
        logger.debug << "Calling function perform_lqr_rescale()..." << endl;
        Image rescaled_image =
            perform_lqr_rescale(image, target_width, target_height, cli_arguments.mask_file);
        if (fit) {
            Geometry downscale(cli_arguments.input_width, cli_arguments.input_height);
            downscale.greater(true);
            downscale.less(false);
            rescaled_image.resize(downscale);
        }
        logger.debug << "Exit from function perform_lqr_rescale()" << endl;
        Magick::ColorspaceType output_colorspace = input_colorspace;
        if (cli_arguments.sRGB)
            output_colorspace = Magick::sRGBColorspace;
        bool save_as_8bit = cli_arguments.sRGB && cli_arguments.mode == FIT;
        save_image(rescaled_image, cli_arguments.output_file, output_colorspace, save_as_8bit,
                   cli_arguments.image_quality);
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

    return 0;
}
