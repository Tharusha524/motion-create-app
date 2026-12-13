// A stand-in for the drawing program (sd-cli) in tests: same arguments, no
// model. It prints progress lines like the real one and writes a small
// picture (a PPM file, whatever the output name) of the asked size / 8.
// What it does depends on words in the prompt:
//   FAIL  -> "[ERROR] failed to load model" and exit code 1
//   CRASH -> ends at once as a crash
//   SLOW  -> 100 steps, 50 ms apart (to test Stop)
//   NOPIC -> succeeds without writing a picture
//   "white background" (a thing, TD-049) -> a red disk on white, except
//   for a single umbrella: plain white (nothing to cut out)
// The arguments are echoed, one per line, after "args".
// With "--mode upscale" it reads the size of the --init-img PNG and writes
// an orange picture 4x as big (a PPM file); an input name with FAIL fails.
#ifdef _MSC_VER
#define _CRT_SECURE_NO_WARNINGS
#endif
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#ifdef _WIN32
#include <intrin.h>
#endif

int main(int argc, char** argv)
{
    std::string prompt, output, mode, input;
    int width = 512, height = 512, steps = 2;
    std::printf("args\n");
    for (int i = 1; i < argc; ++i) {
        std::printf("%s\n", argv[i]);
        if (i + 1 >= argc)
            continue;
        if (std::strcmp(argv[i], "--prompt") == 0)
            prompt = argv[i + 1];
        else if (std::strcmp(argv[i], "--output") == 0)
            output = argv[i + 1];
        else if (std::strcmp(argv[i], "--width") == 0)
            width = std::atoi(argv[i + 1]);
        else if (std::strcmp(argv[i], "--height") == 0)
            height = std::atoi(argv[i + 1]);
        else if (std::strcmp(argv[i], "--steps") == 0)
            steps = std::atoi(argv[i + 1]);
        else if (std::strcmp(argv[i], "--mode") == 0)
            mode = argv[i + 1];
        else if (std::strcmp(argv[i], "--init-img") == 0)
            input = argv[i + 1];
    }
    if (mode == "upscale") {
        if (input.find("FAIL") != std::string::npos) {
            std::printf("[ERROR] failed to load upscaler\n");
            return 1;
        }
        FILE* in = std::fopen(input.c_str(), "rb");
        if (!in)
            return 4;
        unsigned char head[24] = {};
        const size_t got = std::fread(head, 1, 24, in);
        std::fclose(in);
        if (got < 24)
            return 5;
        // PNG: the width and height are big-endian at bytes 16 and 20.
        const int w = (head[16] << 24 | head[17] << 16 | head[18] << 8 | head[19]) * 4;
        const int h = (head[20] << 24 | head[21] << 16 | head[22] << 8 | head[23]) * 4;
        std::printf("  |==========| 1/1 - 0.05s/it\r\n[INFO ] upscale completed\n");
        FILE* f = std::fopen(output.c_str(), "wb");
        if (!f)
            return 3;
        std::fprintf(f, "P6\n%d %d\n255\n", w, h);
        const unsigned char px[3] = {240, 140, 30};
        for (int i = 0; i < w * h; ++i)
            std::fwrite(px, 1, 3, f);
        std::fclose(f);
        return 0;
    }
    std::printf("[INFO ] loading model\n");
    std::fflush(stdout);
    if (prompt.find("FAIL") != std::string::npos) {
        std::printf("[ERROR] failed to load model\n");
        return 1;
    }
    if (prompt.find("CRASH") != std::string::npos)
#ifdef _WIN32
        __fastfail(7);
#else
        std::abort();
#endif
    const bool slow = prompt.find("SLOW") != std::string::npos;
    if (slow)
        steps = 100;
    for (int s = 1; s <= steps; ++s) {
        std::printf("  |==========| %d/%d - 0.05s/it\r", s, steps);
        std::fflush(stdout);
        if (slow)
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    std::printf("\n[INFO ] sampling completed\n");
    if (prompt.find("NOPIC") != std::string::npos || output.empty())
        return 0;
    const int w = width / 8 > 0 ? width / 8 : 1, h = height / 8 > 0 ? height / 8 : 1;
    FILE* f = std::fopen(output.c_str(), "wb");
    if (!f)
        return 3;
    std::fprintf(f, "P6\n%d %d\n255\n", w, h);
    if (prompt.find("white background") != std::string::npos) {
        const bool nothing = prompt.find("single umbrella") != std::string::npos;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                const int dx = 2 * x - w, dy = 2 * y - h;
                const bool disk = !nothing && dx * dx + dy * dy < (w * w) / 4;
                const unsigned char px[3] = {255, static_cast<unsigned char>(disk ? 40 : 255),
                                             static_cast<unsigned char>(disk ? 40 : 255)};
                std::fwrite(px, 1, 3, f);
            }
        }
        std::fclose(f);
        std::printf("save result image to '%s'\n", output.c_str());
        return 0;
    }
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            // Sky blue above, grass green below.
            const unsigned char px[3] = {static_cast<unsigned char>(y < h / 2 ? 120 : 90),
                                         static_cast<unsigned char>(y < h / 2 ? 190 : 180),
                                         static_cast<unsigned char>(y < h / 2 ? 240 : 70)};
            std::fwrite(px, 1, 3, f);
        }
    }
    std::fclose(f);
    std::printf("save result image to '%s'\n", output.c_str());
    return 0;
}
