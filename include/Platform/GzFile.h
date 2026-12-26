#ifndef HOMM3_PLATFORM_GZFILE_H
#define HOMM3_PLATFORM_GZFILE_H

#include "Platform/Utf8.h"
#include <zlib.h>

#include "OpenFile.h"
#include "PlatformTypes.h"

// zlib's gzopen of a game path (File.h): saved games, maps and campaigns.
namespace platform {

gzFile PLATFORM_CALL openGzFile(utf8::View path, const char* mode);

// What a file says before anything is unpacked.
struct FileStart {
    FileTime changed;
    char bytes[10];     // the header of a gzip file
    u32 count;          // of these, fewer for a shorter file
};

// Opens a file to be read and tells its start. The file is opened once for all
// of it, which on a slow card is most of the time.
gzFile PLATFORM_CALL openGzFile(utf8::View path, FileStart* start);

}

#endif
