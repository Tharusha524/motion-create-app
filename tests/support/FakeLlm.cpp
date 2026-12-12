// A stand-in for cf_llm in tests: same arguments and output protocol, no
// model. What it does depends on words in the request:
//   FAIL  -> "error: The test model refuses." and exit code 2
//   CRASH -> ends at once as a crash (__fastfail, as abort() does in release
//            builds; no debug-CRT message box)
//   SLOW  -> writes 200 small pieces, 50 ms apart (to test Stop)
//   THINK -> answers with a thinking block and markdown
// Otherwise it writes a two-scene script, split so that a multi-byte UTF-8
// character arrives in two pieces. The arguments are echoed on stderr.
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <iterator>
#include <string>
#include <thread>

#ifdef _WIN32
#include <fcntl.h>
#include <intrin.h>
#include <io.h>
#endif

static void out(const std::string& s)
{
    std::fwrite(s.data(), 1, s.size(), stdout);
    std::fflush(stdout);
}

int main(int argc, char** argv)
{
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);
    _setmode(_fileno(stdin), _O_BINARY);
#endif
    std::string args;
    bool info = false;
    for (int i = 1; i < argc; ++i) {
        args += std::string(" ") + argv[i];
        info = info || std::strcmp(argv[i], "--info") == 0;
    }
    std::fprintf(stderr, "args%s\n", args.c_str());
    if (info) {
        out("{\"name\":\"Fake\",\"parameters\":1}\n");
        return 0;
    }
    const std::string request((std::istreambuf_iterator<char>(std::cin)), std::istreambuf_iterator<char>());
    std::fprintf(stderr, "loading 0\nloading 50\nloading 100\nloaded\nprompt %d\n", int(request.size() / 4));
    std::fflush(stderr);
    if (request.find("FAIL") != std::string::npos) {
        std::fprintf(stderr, "error: The test model refuses.\n");
        return 2;
    }
    if (request.find("CRASH") != std::string::npos)
#ifdef _WIN32
        __fastfail(7); // FAST_FAIL_FATAL_APP_EXIT
#else
        std::abort();
#endif
    if (request.find("SLOW") != std::string::npos) {
        for (int i = 0; i < 200; ++i) {
            out(i == 0 ? "Scene 1: Slow\n" : "Mia waits. ");
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        std::fprintf(stderr, "done 200 20.0\n");
        return 0;
    }
    if (request.find("THINK") != std::string::npos) {
        out("<think>\nLet me plan this.\n</think>\n\nHere is the script:\n```\n**Scene 1: The park**\n"
            "- Mia runs.\nNarration: It was sunny.\n```\n");
        std::fprintf(stderr, "done 30 15.0\n");
        return 0;
    }
    // "Café" with its é (C3 A9) split over two writes.
    const char* pieces[] = {"Scene 1: The ", "Caf\xC3", "\xA9\nSetting: room\nCharacters: Mia, Leo\n",
                            "Mia walks to the table.\nMia (happy): Hello, Leo!\n",
                            "Leo waves.\n\nScene 2: The park\nSetting: park\nLeo runs across the grass.\n",
                            "Narrator: They played until dark.\n"};
    for (const char* p : pieces) {
        out(p);
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    std::fprintf(stderr, "done 42 12.5\n");
    return 0;
}
