#include <iostream>
#include <vector>

#include <Magick++.h>
#include <lqr.h> // Библиотека liblqr

using std::cerr;
using std::endl;
using std::string;
using std::vector;

using Magick::Geometry;
using Magick::Image;

// Константа смещения, рекомендованная в документации lqr (от 100 до 10000)
const int BIAS_FACTOR = 5000;

void perform_lqr_rescale(const string& input_path, const string& output_path, int new_width,
                         int new_height, const string& mask_path) {
    cerr << "Вошел в функцию perform_lqr_rescale()." << endl;
    // Обязательно инициализируем ImageMagick
    Magick::InitializeMagick(nullptr);
    cerr << "Инициализировал ImageMagick." << endl;

    Image image;
    Image mask_img;

    try {
        cerr << "Читаю входной файл..." << endl;
        image.read(input_path);
        cerr << "Входной файл прочитан. Изображение инициализировано (" << image.columns() << "x"
             << image.rows() << ")." << endl;

        cerr << "Чтение и подготовка маски (8-бит RGB/Grayscale)" << endl;
        mask_img.read(mask_path);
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
        cerr << "Загружаем пиксели маски (RGB, 8-бит) в буфер. Размер: " << mask_size << " байт."
             << endl;
        mask_img.write(0, 0, image.columns(), image.rows(), "RGB", Magick::CharPixel,
                       mask_buffer.data());

        cerr << "Определение каналов основного изображения..." << endl;
        int image_channels = image.alpha() ? 4 : 3;
        if (image.channels() > 4) {
            cerr << "Внимание: Обнаружено более 4 каналов. Принудительно используем 3 (RGB)."
                 << endl;
            image_channels = 3;
        }

        cerr << "Фактическое количество каналов: " << image_channels << endl;
        string map_type = (image_channels == 4) ? "RGBA" : "RGB";

        // Буфер для основного изображения (32-бит float)
        size_t image_buffer_size = image.columns() * image.rows() * image_channels;
        cerr << "Ожидаемая длина буфера изображения (без учёта размера float32): "
             << image_buffer_size << endl;
        vector<gfloat> image_buffer(image_buffer_size);

        cerr << "Загружаем пиксели изображения (32-бит float) в буфер с типом: " << map_type
             << endl;
        image.write(0, 0, image.columns(), image.rows(), map_type.c_str(), Magick::FloatPixel,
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

        cerr << "Установка смещения (применение маски)" << endl;
        lqr_carver_init(carver, 0, 0.0);

        LqrRetVal status =
            lqr_carver_bias_add_rgb(carver, mask_buffer.data(), BIAS_FACTOR, mask_channels);

        if (status != LQR_OK) {
            cerr << "Ошибка при добавлении смещения. Код: " << status << endl;
        } else {
            std::cout << "Маска успешно применена со смещением: " << BIAS_FACTOR << endl;
        }

        cerr << "Выполнение изменения размера: " << new_width << "x" << new_height << endl;
        lqr_carver_resize(carver, new_width, new_height);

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

        gint x_coord = 0, y_coord = 0;
        gfloat* packet;
        size_t current_subpixel_index = 0; // Наш индекс в result_buffer

        cerr << "Starting while loop..." << endl;
        // Исправленная логика цикла: теперь он должен работать, если lqr_carver_resize не повредил
        // память
        while (lqr_carver_scan_ext(carver, &x_coord, &y_coord, (void**)&packet)) {

            // Отладочное сообщение, которое выводится только для первого пикселя
            if (current_subpixel_index == 0) {
                cerr << "Копируем первый пиксель: (" << x_coord << ", " << y_coord << ") с "
                     << image_channels << " каналами." << endl;
            }

            for (int i = 0; i < image_channels; ++i) {
                // Если считывание будет полным, эта проверка не нужна, но оставляем на всякий
                // случай
                if (current_subpixel_index + i < expected_size) {
                    result_buffer[current_subpixel_index + i] = packet[i];
                } else {
                    cerr << "!!! ВНИМАНИЕ: carver пытается записать данные за пределы "
                            "result_buffer. Прерывание."
                         << endl;
                    // goto cleanup_and_exit;
                    // Код не компилируется. Использую break
                    break;
                }
            }

            current_subpixel_index += image_channels;
        }

        size_t actual_subpixels_read = current_subpixel_index;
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

        cerr << "Сохранение" << endl;
        result_image.write(output_path);

        std::cout << "Успешно сохранено: " << output_path << " (" << final_w << "x" << final_h
                  << ")" << endl;

        // cleanup_and_exit:
        cerr << "Очистка LqrCarver..." << endl;
        lqr_carver_destroy(carver);
        cerr << "Очистка завершена." << endl;

    } catch (const Magick::Exception& error) {
        cerr << "Произошла ошибка Magick++: " << error.what() << endl;
    } catch (const std::runtime_error& error) {
        cerr << "Ошибка: " << error.what() << endl;
    }
}

int main(int argc, char** argv) {
    if (argc < 6) {
        cerr << "Использование: " << argv[0]
             << " <входной.png> <выходной.png> <новая_ширина> <новая_высота> <маска.png>" << endl;
        return 1;
    }

    string input_file = argv[1];
    cerr << "Входной файл: " << input_file << endl;
    string output_file = argv[2];
    cerr << "Выходной файл: " << output_file << endl;
    int width = std::stoi(argv[3]);
    cerr << "Целевая ширина изображения: " << width << endl;
    int height = std::stoi(argv[4]);
    cerr << "Целевая высота изображения: " << height << endl;
    string mask_file = argv[5];
    cerr << "Файл маски: " << mask_file << endl;

    cerr << "Вызываю функцию perform_lqr_rescale()..." << endl;
    perform_lqr_rescale(input_file, output_file, width, height, mask_file);
    cerr << "Вышел из функции perform_lqr_rescale()" << endl;
    return 0;
}
