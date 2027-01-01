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

// The same as writeWholeFile (Folder.h) for a saved game: a crash, an empty
// battery or a full disk in the middle leaves the old one as it was.
//
//     open     Save1.GM1        Save1.GM1.new  is written
//     close    Save1.GM1  <---  Save1.GM1.new  once it was read again
//
// The path is the same for both, and the current folder too.
gzFile PLATFORM_CALL openWholeGzFile(utf8::View path, const char* mode);
// isWhole is false if the caller could not write all. False with errno set if
// the old file is still there.
bool PLATFORM_CALL closeWholeGzFile(gzFile file, utf8::View path, bool isWhole);

}

#endif
