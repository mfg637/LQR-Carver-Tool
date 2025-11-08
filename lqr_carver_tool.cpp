#include <iostream>
#include <vector>

#include <Magick++.h>
#include <cxxopts.hpp>
#include <lqr.h> // Библиотека liblqr

using std::cerr;
using std::endl;
using std::string;
using std::vector;

using Magick::Geometry;
using Magick::Image;

// Константа смещения, рекомендованная в документации lqr (от 100 до 10000)
const int BIAS_FACTOR = 5000;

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

void save_image(Image& image, const string& output_path) {
    cerr << "Сохранение" << endl;
    image.write(output_path);

    std::cout << "Успешно сохранено: " << output_path << " (" << image.columns() << "x"
              << image.rows() << ")" << "\n";
}

Image perform_lqr_rescale(Image& image, int target_width, int target_height,
                          const std::optional<string>& mask_path) {
    cerr << "Вошел в функцию perform_lqr_rescale()." << endl;
    // Обязательно инициализируем ImageMagick

    Image mask_img;

    cerr << "Определение каналов основного изображения..." << endl;
    int image_channels = image.alpha() ? 4 : 3;
    if (image.channels() > 4) {
        cerr << "Внимание: Обнаружено более 4 каналов. Принудительно используем 3 (RGB)." << endl;
        image_channels = 3;
    }

    cerr << "Фактическое количество каналов: " << image_channels << endl;
    string map_type = (image_channels == 4) ? "RGBA" : "RGB";

    // Буфер для основного изображения (32-бит float)
    size_t image_buffer_size = image.columns() * image.rows() * image_channels;
    cerr << "Ожидаемая длина буфера изображения (без учёта размера float32): " << image_buffer_size
         << endl;
    vector<gfloat> image_buffer(image_buffer_size);

    cerr << "Загружаем пиксели изображения (32-бит float) в буфер с типом: " << map_type << endl;
    image.write(0, 0, image.columns(), image.rows(), map_type, Magick::FloatPixel,
                image_buffer.data());

    cerr << "Инициализация LqrCarver..." << endl;
    LqrCarver* carver = lqr_carver_new_ext(image_buffer.data(), (int)image.columns(),
                                           (int)image.rows(), image_channels, LQR_COLDEPTH_32F);

    if (!carver) {
        throw std::runtime_error("Не удалось инициализировать LqrCarver.");
    } else {
        cerr << "Объект LqrCarver инициализирован." << endl;
    }

    // === ФИНАЛЬНОЕ ИСПРАВЛЕНИЕ: ПРЕДОТВРАЩЕНИЕ ПОВРЕЖДЕНИЯ КУЧИ ===
    // Сообщаем LqrCarver, что он не должен пытаться освободить image_buffer.data(),
    // так как он управляется std::vector. Это устраняет SIGSEGV при выходе.
    lqr_carver_set_preserve_input_image(carver);
    cerr << "lqr_carver_set_preserve_input_image() вызван." << endl;
    // ==========================================================
    lqr_carver_init(carver, 0, 0.0);

    if (mask_path) {
        const string& path = *mask_path;
        if (!path.empty()) {
            cerr << "Чтение и подготовка маски (8-бит RGB/Grayscale)" << endl;
            mask_img.read(path);
            cerr << "Файл маски прочитан" << endl;

            // Убеждаемся, что маска имеет тот же размер
            if (mask_img.columns() != image.columns() || mask_img.rows() != image.rows()) {
                cerr << "ВНИМАНИЕ: Маска имеет другой размер. Выполняю ресайз маски." << endl;
                mask_img.resize(Geometry(image.columns(), image.rows()));
            }
            mask_img.magick("PNG"); // Убедимся, что формат PNG

            // Буфер для данных маски (8-бит RGB)
            int mask_channels = 3;
            size_t mask_size = image.columns() * image.rows() * mask_channels;
            vector<guchar> mask_buffer(mask_size);
            cerr << "Загружаем пиксели маски (RGB, 8-бит) в буфер. Размер: " << mask_size
                 << " байт." << endl;
            mask_img.write(0, 0, image.columns(), image.rows(), "RGB", Magick::CharPixel,
                           mask_buffer.data());

            cerr << "Установка смещения (применение маски)" << endl;
            LqrRetVal status =
                lqr_carver_bias_add_rgb(carver, mask_buffer.data(), BIAS_FACTOR, mask_channels);

            if (status != LQR_OK) {
                cerr << "Bias addition error. Error code: " << status << endl;
            } else {
                std::cout << "Mask sucessfully aplied with bias: " << BIAS_FACTOR << endl;
            }
        }
    }

    cerr << "Выполнение изменения размера: " << target_width << "x" << target_height << endl;
    lqr_carver_resize(carver, target_width, target_height);

    cerr << "Считывание результата LQR в новый буфер" << endl;
    size_t final_w = lqr_carver_get_width(carver);
    size_t final_h = lqr_carver_get_height(carver);
    size_t expected_total_pixels = final_w * final_h;
    size_t expected_size = expected_total_pixels * image_channels;

    cerr << "LqrCarver сканирует данные в 32-битный float буфер. Ожидаемый размер: " << final_w
         << "x" << final_h << " (" << expected_size << " субпикселей)" << endl;

    // Пересоздаем буфер, используя окончательные размеры
    vector<gfloat> result_buffer(expected_size);

    cerr << "Перематываем carver и сканируем данные (lqr_carver_scan_reset)" << endl;
    lqr_carver_scan_reset(carver);

    gint x_coord{}, y_coord{};
    gfloat* packet;
    size_t current_subpixel_offset{0}, subpixels_count{0}; // Наш индекс в result_buffer

    cerr << "Starting while loop..." << endl;
    // Исправленная логика цикла: теперь он должен работать, если lqr_carver_resize не повредил
    // память
    while (lqr_carver_scan_ext(carver, &x_coord, &y_coord, (void**)&packet)) {
        // cerr << "x = " << x_coord << ", y = " << y_coord << "\n";

        // Отладочное сообщение, которое выводится только для первого пикселя
        if (subpixels_count == 0) {
            cerr << "Копируем первый пиксель: (" << x_coord << ", " << y_coord << ") с "
                 << image_channels << " каналами." << endl;
        }
        current_subpixel_offset = (y_coord * final_w + x_coord) * image_channels;

        for (int i = 0; i < image_channels; ++i) {
            // Если считывание будет полным, эта проверка не нужна, но оставляем на всякий
            // случай
            if (current_subpixel_offset + i < expected_size) {
                result_buffer[current_subpixel_offset + i] = packet[i];
                subpixels_count++;
            } else {
                cerr << "!!! ВНИМАНИЕ: carver пытается записать данные за пределы "
                        "result_buffer. Прерывание."
                     << endl;
                // goto cleanup_and_exit;
                // Код не компилируется. Использую break
                break;
            }
        }
    }

    size_t actual_subpixels_read = subpixels_count;
    // Проверка, которая укажет на сбой при сканировании (неполное чтение)
    if (actual_subpixels_read < expected_size) {
        cerr << "!!! ВНИМАНИЕ: Ожидалось " << expected_size << " субпикселей, прочитано "
             << actual_subpixels_read
             << ". Это, вероятно, указывает на сбой внутри lqr_carver_resize." << endl;
    } else {
        cerr << "Сканирование завершено. Прочитано " << actual_subpixels_read << " субпикселей."
             << endl;
    }

    cerr << "Создание нового изображения Magick++ из результата" << endl;
    // Мы используем конечные размеры
    Image result_image(Geometry(final_w, final_h), Magick::Color("black"));
    result_image.magick("PNG");

    cerr << "Загрузка пикселей из 32-битного float буфера" << endl;
    // Используем 3 канала при записи (если Alpha не был настроен)
    // Чтобы избежать проблем с чтением/записью Magick++ при неполном буфере,
    // мы можем использовать map_type, который соответствует количеству каналов, если чтение
    // было полным
    string final_map_type = (image_channels == 4) ? "RGBA" : "RGB";
    result_image.read(final_w, final_h, final_map_type.c_str(), Magick::FloatPixel,
                      result_buffer.data());

    // cleanup_and_exit:
    cerr << "Очистка LqrCarver..." << endl;
    lqr_carver_destroy(carver);
    cerr << "Очистка завершена." << endl;

    return result_image;
}

int main(int argc, char** argv) {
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
        "help", "Show help message");
    try {
        auto result = options.parse(argc, argv);

        if (result.count("help") || argc == 1) {
            std::cout << options.help() << "\n";
            std::cout << "Mode \"exact\" takes width and height and performs LQR scale "
                      << "to fit exact size\n";
            std::cout << "Mode \"stretch\" streches the image to fit aspect ratio "
                      << "that given as rational number represented by width and height arguments."
                      << "\n";
            std::cout << "Mode \"shrink\" shrinks the image to fit aspect ratio "
                      << "that given as rational number represented by width and height arguments."
                      << "\n";
            std::cout << "Mode \"fit\" streches the image to fit aspect ratio "
                      << "than scales image down to fit the given size.";
            return 0;
        }

        // 2. Проверка обязательных аргументов
        if (!result.count("input") || !result.count("output") || !result.count("width") ||
            !result.count("height")) {
            throw std::runtime_error("Required arguments is not set.");
        }

        // 3. Получение и обработка значений
        string input_file = result["input"].as<std::string>();
        string output_file = result["output"].as<std::string>();
        int input_width = result["width"].as<int>();
        int input_height = result["height"].as<int>();
        string mask_file = result["mask"].as<std::string>();
        unsigned int target_width{}, target_height{};
        bool fit = false;

        std::cerr << "Input file: " << input_file << endl;
        std::cerr << "Output file: " << output_file << endl;
        std::cerr << "Width value: " << input_width << endl;
        std::cerr << "Height value: " << input_height << endl;
        if (mask_file.empty())
            std::cerr << "The mask file is not set." << endl;
        else
            std::cerr << "Mask file: " << mask_file << endl;

        Magick::InitializeMagick(nullptr);
        cerr << "Initializing ImageMagick." << endl;
        Image image;
        cerr << "Reading input file..." << endl;
        image.read(input_file);
        ImageSize source_image_size(image);
        cerr << "Done reading input file. Image initialized (" << source_image_size.width << "x"
             << source_image_size.height << ")." << endl;

        auto modes = options.parse(argc, argv);

        int mode_count = 0;
        if (result.count("exact"))
            mode_count++;
        if (result.count("stretch"))
            mode_count++;
        if (result.count("shrink"))
            mode_count++;
        if (result.count("fit"))
            mode_count++;

        if (mode_count != 1) {
            throw std::runtime_error(
                "Должен быть выбран ровно один режим: --exact, --stretch, --shrink или --fit.");
        }

        if (modes.count("exact")) {
            std::cerr << "Режим 1: Точный размер." << std::endl;
            target_width = input_width;
            target_height = input_height;
        } else if (modes.count("stretch")) {
            ImageSize target_aspect_ratio(input_width, input_height);
            std::cerr << "Режим 2: Растягивание холста (соотношение)." << std::endl;
            ImageSize target_size = stretch_to_aspect_ratio(source_image_size, target_aspect_ratio);
            target_width = target_size.width;
            target_height = target_size.height;
        } else if (modes.count("shrink")) {
            ImageSize target_aspect_ratio(input_width, input_height);
            std::cerr << "Режим 3: Shrinking canvas (aspect ratio)." << std::endl;
            ImageSize target_size = shrink_to_aspect_ratio(source_image_size, target_aspect_ratio);
            target_width = target_size.width;
            target_height = target_size.height;
        } else if (modes.count("fit")) {
            ImageSize target_aspect_ratio(input_width, input_height);
            std::cerr << "Режим 4: downscaling." << std::endl;
            ImageSize target_size = stretch_to_aspect_ratio(source_image_size, target_aspect_ratio);
            target_width = target_size.width;
            target_height = target_size.height;
            fit = true;
        }
        // ... и так далее для --shrink и --fit

        cerr << "Calling function perform_lqr_rescale()..." << endl;
        Image rescaled_image = perform_lqr_rescale(image, target_width, target_height, mask_file);
        if (fit)
            rescaled_image.resize(Geometry(input_width, input_height));
        cerr << "Exit from function perform_lqr_rescale()" << endl;
        save_image(rescaled_image, output_file);
    } catch (const cxxopts::exceptions::exception& e) {
        std::cerr << "Argument parsing error: " << e.what() << "\n";
        std::cerr << "User --help to see a list of arguments." << "\n";
        return 1;
    } catch (const Magick::Exception& error) {
        cerr << "Произошла ошибка Magick++: " << error.what() << endl;
    } catch (const std::runtime_error& error) {
        cerr << "Ошибка: " << error.what() << endl;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }

    return 0;
}
