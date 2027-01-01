// A file that takes the place of another, on a system that renames none over
// another:
//
//     old file   Save1.GM1     --> Save1.GM1.before --> removed
//     new file   Save1.GM1.new ------------------------> Save1.GM1
//
// The program can end between any two steps, and one of the two files is whole.
#ifndef HOMM3_PLATFORM_SWITCH_REPLACE_H
#define HOMM3_PLATFORM_SWITCH_REPLACE_H

#include <string>

namespace platform::console {

using Rename = int (*)(const char* from, const char* to);

// As rename: 0, or -1 with errno set and the old file in its place.
int replaceFile(const char* from, const char* to, Rename rename);

// Gives the old files of a folder their names back where the program ended
// before the new one had its own.
void bringBackFiles(const std::string& folder);

}

#endif
