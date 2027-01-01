// Folder.h over the game's two roots (../Files.h).
#include "Platform/Folder.h"
#include "Platform/File.h"
#include "Platform/GzFile.h"

#include "../Files.h"
#include "../Host.h"
#include "../System.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

#include <strings.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace {

struct Search {
    std::vector<platform::files::Entry> entries;
    std::size_t next = 0;
};

bool take(Search& search, platform::FoundFile* found)
{
    if (search.next >= search.entries.size())
        return false;
    const platform::files::Entry& entry = search.entries[search.next++];
    std::snprintf(found->name, sizeof(found->name), "%s", entry.name.c_str());
    found->time_write = static_cast<i32>(entry.modified);
    found->size = static_cast<u32>(entry.size);
    return true;
}

}

void platform::currentFolder(char* buffer, std::size_t size)
{
    std::string folder = files::currentFolder();
    if (folder.size() >= size)
        host::report("folder", "the current folder %s does not fit in %zu bytes", folder.c_str(), size);
    std::snprintf(buffer, size, "%s", folder.c_str());
}

bool platform::changeFolder(const char* path)
{
    // The game goes on in the wrong folder, as it does on Windows.
    bool changed = files::changeFolder(path);
    if (!changed)
        host::log("no folder %s in %s", path, files::currentFolder().c_str());
    return changed;
}

// A file about to be written has its folders made.
std::string platform::playersFolder(const char* path, bool makes)
{
    const std::string file = files::forWriting((std::string(path) + "\\_").c_str(), makes);
    return file.substr(0, file.rfind('/'));
}

std::string platform::installedFolder(const char* path)
{
    return files::installed(path);
}

// The search is an address.
intptr_t platform::findFirst(const char* pattern, FoundFile* found)
{
    Search* search = new Search { files::list(pattern), 0 };
    if (take(*search, found))
        return reinterpret_cast<intptr_t>(search);
    delete search;
    return -1;
}

bool platform::findNext(intptr_t search, FoundFile* found)
{
    return take(*reinterpret_cast<Search*>(search), found);
}

void platform::closeFind(intptr_t search)
{
    delete reinterpret_cast<Search*>(search);
}

platform::RememberedFolders::RememberedFolders()
{
    files::rememberFolders(true);
}

platform::RememberedFolders::~RememberedFolders()
{
    files::rememberFolders(false);
}

bool platform::fileExists(const char* path)
{
    return files::forReading(path).has_value();
}

bool platform::isSameFile(const char* path, const char* other)
{
    std::error_code error;
    return std::strcmp(path, other) == 0
        || (strcasecmp(path, other) == 0 && std::filesystem::equivalent(systemPathOf(path), systemPathOf(other), error));
}

// Only the player's own files; the installed game stays as it is.
bool platform::deleteFile(const char* path)
{
    const std::optional<std::string> found = files::forReading(path);
    if (!found) {
        host::log("no file %s to delete in %s", path, files::currentFolder().c_str());
        return false;
    }
    if (files::inInstalledGame(*found)) {
        host::log("%s belongs to the installed game and is not deleted", found->c_str());
        return false;
    }
    if (unlink(found->c_str()) != 0) {
        host::report("file", "cannot delete %s: %s", found->c_str(), std::strerror(errno));
        return false;
    }
    return true;
}

// The path can be one of the system's, which spells the same folder in several
// ways.
bool platform::fileIsInstalled(const char* path)
{
    namespace fs = std::filesystem;
    const std::optional<std::string> found = files::forReading(path);
    std::error_code error;
    const fs::path file = found ? fs::canonical(*found, error) : fs::path();
    const fs::path root = fs::canonical(host::dataRoot(), error);
    return !file.empty() && !root.empty()
        && std::mismatch(root.begin(), root.end(), file.begin(), file.end()).first == root.end();
}

bool platform::fileIsWritable(const char* path)
{
    namespace fs = std::filesystem;
    const std::optional<std::string> found = files::forReading(path);
    std::error_code error;
    return found && !fileIsInstalled(path)
        && (fs::status(*found, error).permissions() & fs::perms::owner_write) != fs::perms::none;
}

bool platform::holdFile(const char* path)
{
    return system::holdFile(files::forWriting(path));
}

namespace {

// Where a whole file goes: the player's own, also through a link.
std::string placeOf(const char* path)
{
    namespace fs = std::filesystem;
    const std::string file = platform::files::forWriting(path);
    std::error_code error;
    if (platform::fileIsInstalled(path))
        return file;
    const fs::path linked = fs::canonical(file, error);
    return error ? file : linked.string();
}

// The new file's name until it is whole.
std::string partOf(const std::string& file)
{
    return file + ".new";
}

std::error_code lastError()
{
    return std::error_code(errno ? errno : EIO, std::generic_category());
}

// The part takes the place and the permissions of the file, or goes if there
// was an error. False with errno set then, and the old file is as it was.
bool finish(const std::string& file, std::error_code error)
{
    namespace fs = std::filesystem;
    const std::string part = partOf(file);
    std::error_code ignored;
    const fs::file_status old = fs::status(file, ignored);
    // Not std::rename, which replaces no file on Windows.
    if (!error)
        fs::rename(part, file, error);
    if (error) {
        std::remove(part.c_str());
        platform::host::report("file", "cannot write %s: %s", file.c_str(), error.message().c_str());
        errno = error.default_error_condition().value();
        return false;
    }
    // Not every file system has permissions to set.
    if (fs::exists(old))
        fs::permissions(file, old.permissions(), ignored);
    return true;
}

// Whether as many bytes as were written can be read again. The checksum is not
// asked: the original's is wrong for some games (docs/optional-fixes.md).
bool holds(const std::string& packed, z_off_t size)
{
    gzFile file = gzopen(packed.c_str(), "rb");
    if (!file)
        return false;
    std::vector<char> bytes(1 << 16);
    z_off_t found = 0;
    i32 count;
    while ((count = gzread(file, bytes.data(), static_cast<unsigned>(bytes.size()))) > 0)
        found += count;
    gzclose(file);
    return found == size;
}

}

bool platform::writeWholeFile(const char* path, const std::string& data)
{
    const std::string file = placeOf(path);
    std::error_code error;
    errno = 0;
    if (std::FILE* out = std::fopen(partOf(file).c_str(), "wb")) {
        if (std::fwrite(data.data(), 1, data.size(), out) != data.size())
            error = lastError();
        if (std::fclose(out) != 0 && !error)
            error = lastError();
    } else {
        error = lastError();
    }
    return finish(file, error);
}

gzFile platform::openWholeGzFile(const char* path, const char* mode)
{
    const std::string file = placeOf(path);
    // One that may not be changed is not replaced either.
    if (access(file.c_str(), F_OK) == 0) {
        std::FILE* old = std::fopen(file.c_str(), "r+b");
        if (!old) {
            host::report("file", "write %s: %s", file.c_str(), std::strerror(errno));
            return nullptr;
        }
        std::fclose(old);
    }
    gzFile part = gzopen(partOf(file).c_str(), mode);
    if (!part)
        host::report("file", "write %s: %s", file.c_str(), std::strerror(errno));
    return part;
}

bool platform::closeWholeGzFile(gzFile part, const char* path, bool isWhole)
{
    const std::string file = placeOf(path);
    const z_off_t size = gztell(part);
    // Else it says why the caller could not.
    if (isWhole)
        errno = 0;
    const bool closed = gzclose(part) == Z_OK;
    std::error_code error;
    if (!closed || !isWhole || !holds(partOf(file), size))
        error = lastError();
    return finish(file, error);
}

// The space for the player's folder, in clusters of 32 KB as FAT had them.
// More than 2 GB is reported as 2 GB, as Windows 98 does: the game's
// product of the three would wrap at 4 GB and could come out small.
bool platform::diskSpace(u32* sectorsPerCluster, u32* bytesPerSector,
                         u32* freeClusters, u32* totalClusters)
{
    struct statvfs status;
    if (statvfs(host::userRoot().c_str(), &status) != 0) {
        host::report("folder", "no free space of %s: %s", host::userRoot().c_str(), std::strerror(errno));
        return false;
    }
    const u64 cluster = 64 * 512;
    auto clusters = [&](u64 blocks) {
        return static_cast<u32>(
            std::min<u64>(blocks * status.f_frsize / cluster, 0x10000));
    };
    *sectorsPerCluster = 64;
    *bytesPerSector = 512;
    *freeClusters = clusters(status.f_bavail);
    *totalClusters = clusters(status.f_blocks);
    return true;
}
