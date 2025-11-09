#include "lqr_processing.hpp"
#include "lqr/lqr_base.h"

ImageChannels calc_image_channels(Image& image) {
    cerr << "Определение каналов основного изображения..." << endl;
    int image_channels = image.alpha() ? 4 : 3;
    if (image.channels() > 4) {
        cerr << "Внимание: Обнаружено более 4 каналов. Принудительно "
                "используем 3 (RGB)."
             << endl;
        image_channels = 3;
    }

    cerr << "Фактическое количество каналов: " << image_channels << endl;
    string map_type = (image_channels == 4) ? "RGBA" : "RGB";

    return ImageChannels(image_channels, map_type);
}

vector<NATIVE_PIXEL_TYPE> image_to_array(Image& image) {
    ImageChannels channels = calc_image_channels(image);

    // Буфер для основного изображения (32-бит float)
    size_t image_buffer_size = image.columns() * image.rows() * channels.count;
    cerr << "Ожидаемая длина буфера изображения (без учёта размера " << PIXEL_TYPE_STRING
         << "): " << image_buffer_size << endl;
    vector<NATIVE_PIXEL_TYPE> image_buffer(image_buffer_size);

    cerr << "Загружаем пиксели изображения (" << PIXEL_TYPE_STRING
         << ") в буфер с типом: " << channels.type << endl;
    image.write(0, 0, image.columns(), image.rows(), channels.type, IMAGICK_PIXEL_TYPE,
                image_buffer.data());

    cerr << "Инициализация LqrCarver..." << endl;
    return image_buffer;
}

void load_image_from_carver(Image& result_image, LqrCarver* carver, size_t final_w,
                            size_t final_h, ImageChannels channels) {
    size_t expected_total_pixels = final_w * final_h;
    size_t expected_size = expected_total_pixels * channels.count;

    cerr << "LqrCarver сканирует данные в " << PIXEL_TYPE_STRING
         << " буфер. Ожидаемый "
            "размер: "
         << final_w << "x" << final_h << " (" << expected_size << " субпикселей)" << endl;

    // Пересоздаем буфер, используя окончательные размеры
    vector<NATIVE_PIXEL_TYPE> result_buffer(expected_size);

    gint x_coord{}, y_coord{};
    NATIVE_PIXEL_TYPE* packet;
    size_t current_subpixel_offset{0}, subpixels_count{0}; // Наш индекс в result_buffer

    cerr << "Starting while loop..." << endl;
    // Исправленная логика цикла: теперь он должен работать, если
    // lqr_carver_resize не повредил память
    while (lqr_carver_scan_ext(carver, &x_coord, &y_coord, (void**)&packet)) {
        // cerr << "x = " << x_coord << ", y = " << y_coord << "\n";

        // Отладочное сообщение, которое выводится только для первого пикселя
        if (subpixels_count == 0) {
            cerr << "Копируем первый пиксель: (" << x_coord << ", " << y_coord << ") с "
                 << channels.count << " каналами." << endl;
        }
        current_subpixel_offset = (y_coord * final_w + x_coord) * channels.count;

        for (int i = 0; i < channels.count; ++i) {
            // Если считывание будет полным, эта проверка не нужна, но оставляем
            // на всякий случай
            if (current_subpixel_offset + i < expected_size) {
                result_buffer[current_subpixel_offset + i] = packet[i];
                subpixels_count++;
            } else {
                cerr << "!!! ВНИМАНИЕ: carver пытается записать данные за "
                        "пределы result_buffer. Прерывание."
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
        cerr << "Сканирование завершено. Прочитано " << actual_subpixels_read
             << " субпикселей." << endl;
    }

    cerr << "Создание нового изображения Magick++ из результата" << endl;
    // Мы используем конечные размеры

    cerr << "Загрузка пикселей из " << PIXEL_TYPE_STRING << " буфера" << endl;
    // Используем 3 канала при записи (если Alpha не был настроен)
    // Чтобы избежать проблем с чтением/записью Magick++ при неполном буфере,
    // мы можем использовать map_type, который соответствует количеству каналов,
    // если чтение было полным
    result_image.read(final_w, final_h, channels.type, IMAGICK_PIXEL_TYPE,
                      result_buffer.data());
}

Image perform_lqr_rescale(Image& image, int target_width, int target_height,
                          const std::optional<string>& mask_path) {
    cerr << "Вошел в функцию perform_lqr_rescale()." << endl;

    Image mask_img;

    vector<NATIVE_PIXEL_TYPE> image_buffer = image_to_array(image);

    ImageChannels channels = calc_image_channels(image);
    LqrCarver* carver = lqr_carver_new_ext(image_buffer.data(), (int)image.columns(),
                                           (int)image.rows(), channels.count, LQR_PIXEL_TYPE);

    if (!carver) {
        throw std::runtime_error("Не удалось инициализировать LqrCarver.");
    } else {
        cerr << "Объект LqrCarver инициализирован." << endl;
    }

    // === ФИНАЛЬНОЕ ИСПРАВЛЕНИЕ: ПРЕДОТВРАЩЕНИЕ ПОВРЕЖДЕНИЯ КУЧИ ===
    // Сообщаем LqrCarver, что он не должен пытаться освободить
    // image_buffer.data(), так как он управляется std::vector. Это устраняет
    // SIGSEGV при выходе.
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
                cerr << "ВНИМАНИЕ: Маска имеет другой размер. Выполняю ресайз "
                        "маски."
                     << endl;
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
            LqrRetVal status = lqr_carver_bias_add_rgb(carver, mask_buffer.data(), BIAS_FACTOR,
                                                       mask_channels);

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

    cerr << "Перематываем carver и сканируем данные (lqr_carver_scan_reset)" << endl;
    lqr_carver_scan_reset(carver);

    Image result_image(Geometry(final_w, final_h), Magick::Color("black"));
    load_image_from_carver(result_image, carver, final_w, final_h, channels);

    // cleanup_and_exit:
    cerr << "Очистка LqrCarver..." << endl;
    lqr_carver_destroy(carver);
    cerr << "Очистка завершена." << endl;

    return result_image;
}
