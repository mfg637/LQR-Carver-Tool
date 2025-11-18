# LQR Carver Tool

Command-line tool for content-aware aspect ratio resizing
using the Seam Carving method.

## Features

- Image resizing using the Seam Carving method.
- **Mask support** for protecting important areas from distortion
  (e.g., faces or characters).
- Multiple modes to control resizing behavior:
  - **Stretch**: Enlarges the image to match the target aspect ratio.
    - **Fit**: Similar to `Stretch`, but with additional post-processing,
      (e.g., downsampling to the final target size).
  - **Shrink**: Removes low energy information until it matches
    the target aspect ratio.
  - **Exact**: Manually set the target size for LQR processing.
- Working in default for most ImageMagick builds precision (uint16).
- Additionally, you can change logging level and saving parameters
  (like force sRGB profile, or saving quality).
- Lower hardware requirements than Machine Learning based solutions.

## Why?

I was unable to find any working program that supports the Seam Carving method
with a preservation mask.

Gimp plugin was outdated (only for GIMP 2), and wouldn't build for GIMP 3.

`-liquid_rescale` argument in Image magick utility unable to use preservation mask.

And I couldn't find a better solution than writing a command line application myself.

## Build instructions

This project using CMake build system.

You can build the project with one command by executing `./build.sh`.

Alternatively, build can be done manually with these steps (Linux/Unix):

```bash
mkdir build
cd build
cmake ..
make
```

## Dependencies

- CMake (>= 3.5)
- C compiler with C++17 support (it may be subject to change).
- ImageMagick Q16 build with Magick++ header files.
- liblqr - development version, header files required.
- cxxopts - included in the project as a header-only library.

## Usage

Simple use case can be demonstrated with these command-line arguments:

```bash
./build/lqr_carver_tool -i <input_file> -o <output_file> --fit -w 1920 -h 1080 --srgb
```

### Details

Options `-i` and `-o` set input and output image file paths.

Options `-w` and `-h` set the final image size, target size, or aspect ratio,
depending on the selected mode.

Option `--fit` activates the Fit mode, that stretches image to
target aspect ratio (in this case, it will be 16:9) by seam carving method,
and before saving it, downsamples to fit the final size
(in this case, it will be 1920x1080).

Option `--srgb`, combining with `--fit` mode, tells the program to save the image
in the sRGB color space with 8-bit per subpixel precision (in other words, RGB24).

If you need to supply mask to preserve regions, you can add `-m <mask_file>` option.

## Known issues

- Removing mask support is currently missing.
- Unable to instruct Magick++ to use a linear colorspace.
- Seam carving method may still introduce some distortions.
- Seam carving method unable to extrapolate the image.
  - You might consider using the Resynthesizer plugin for GIMP
    or Machine Learning (AI) methods instead.
- The application was developed for the Linux system
  and has not been tested on other operating systems.

## License

This project is distributed under the **MIT License**.

It uses several side libraries:

- [liblqr](https://github.com/carlobaldassi/liblqr) -
  Distributed under GPL/LGPL v3 License.
- [ImageMagick](https://github.com/ImageMagick/ImageMagick) -
  Distributed under it's own
  [license](https://imagemagick.org/script/license.php).
- [cxxopts](https://github.com/jarro2783/cxxopts) -
  Distributed under MIT license.
