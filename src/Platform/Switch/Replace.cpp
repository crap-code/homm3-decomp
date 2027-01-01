#include "Replace.h"

#include <dirent.h>
#include <sys/stat.h>

#include <cerrno>
#include <cstdio>
#include <cstring>
#include <vector>

namespace platform::console {
namespace {

const char kBefore[] = ".before";

bool isThere(const std::string& path)
{
    struct stat status;
    return stat(path.c_str(), &status) == 0;
}

}

int replaceFile(const char* from, const char* to, Rename rename)
{
    if (!isThere(from) || !isThere(to))
        return rename(from, to);
    const std::string before = std::string(to) + kBefore;
    // The file has its name, so this one is left over.
    std::remove(before.c_str());
    if (rename(to, before.c_str()) != 0)
        return -1;
    if (rename(from, to) != 0) {
        const int error = errno;
        rename(before.c_str(), to);
        errno = error;
        return -1;
    }
    std::remove(before.c_str());
    return 0;
}

void bringBackFiles(const std::string& folder)
{
    std::vector<std::string> left;
    if (DIR* const listing = opendir(folder.c_str())) {
        while (const dirent* const entry = readdir(listing)) {
            const std::string name = entry->d_name;
            const std::size_t end = std::strlen(kBefore);
            if (name.size() > end && name.compare(name.size() - end, end, kBefore) == 0)
                left.push_back(folder + "/" + name);
        }
        closedir(listing);
    }
    for (const std::string& before : left) {
        const std::string file = before.substr(0, before.size() - std::strlen(kBefore));
        if (!isThere(file) && std::rename(before.c_str(), file.c_str()) == 0)
            std::fprintf(stderr, "[homm3] brought back %s\n", file.c_str());
    }
}

}
