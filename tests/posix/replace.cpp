// How a file takes the place of another on the Switch
// (src/Platform/Switch/Replace.cpp), ended after each of its steps.
#include "../../src/Platform/Switch/Replace.h"

#include <cerrno>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

namespace fs = std::filesystem;
namespace console = platform::console;

namespace {

int g_failures = 0;
// The renames that still work.
int g_left = 0;

void check(bool passed, const std::string& what)
{
    if (!passed) {
        std::fprintf(stderr, "FAIL: %s\n", what.c_str());
        ++g_failures;
    }
}

// The console's: never over another file.
int consoleRename(const char* from, const char* to)
{
    if (fs::exists(to)) {
        errno = EEXIST;
        return -1;
    }
    return std::rename(from, to);
}

int failingRename(const char* from, const char* to)
{
    if (g_left-- == 0) {
        errno = EIO;
        return -1;
    }
    return consoleRename(from, to);
}

struct Ended {};
int endingRename(const char* from, const char* to)
{
    if (g_left-- == 0)
        throw Ended();
    return consoleRename(from, to);
}

void write(const fs::path& path, const char* text)
{
    std::ofstream(path) << text;
}

std::string read(const fs::path& path)
{
    std::ifstream file(path);
    return std::string(std::istreambuf_iterator<char>(file), {});
}

}

int main()
{
    const fs::path folder = fs::path("replace-test");
    fs::remove_all(folder);
    fs::create_directory(folder);
    const fs::path saved = folder / "a.gm1";
    const fs::path fresh = folder / "a.gm1.new";
    const fs::path before = folder / "a.gm1.before";
    const std::string to = saved.string();
    const std::string from = fresh.string();

    write(fresh, "1");
    check(console::replaceFile(from.c_str(), to.c_str(), consoleRename) == 0 && read(saved) == "1",
          "a new file");
    write(fresh, "2");
    write(before, "left over");
    check(console::replaceFile(from.c_str(), to.c_str(), consoleRename) == 0 && read(saved) == "2"
              && !fs::exists(fresh) && !fs::exists(before),
          "one that takes the place of another");

    for (int works = 0; works < 2; ++works) {
        write(fresh, "3");
        g_left = works;
        check(console::replaceFile(from.c_str(), to.c_str(), failingRename) == -1 && errno == EIO
                  && read(saved) == "2",
              "the old file is back after an error in step " + std::to_string(works + 1));
        g_left = works;
        try {
            console::replaceFile(from.c_str(), to.c_str(), endingRename);
            check(false, "the program ended");
        } catch (const Ended&) {
        }
        console::bringBackFiles(folder.string());
        check(read(saved) == "2", "the old file is back after an end in step " + std::to_string(works + 1));
    }
    write(before, "1");
    console::bringBackFiles(folder.string());
    check(read(saved) == "2", "a file that has its name stays");
    console::bringBackFiles((folder / "none").string());

    fs::remove_all(folder);
    return g_failures != 0;
}
