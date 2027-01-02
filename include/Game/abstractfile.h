#ifndef HOMM3_ABSTRACTFILE_H
#define HOMM3_ABSTRACTFILE_H

#include <memory>
#include <string>

#include "Platform/Utf8.h"
#include "fixed_ints.h"

// Decodes the texts of an older saved game (oldsave.h).
class TOldTexts {
public:
    virtual ~TOldTexts() {}
    virtual utf8::Text decode(const std::string& bytes) = 0;
};

// The caller supplies the buffer. Both operations return the number
// of bytes transferred.
class TAbstractFile {
public:
    virtual ~TAbstractFile() {}
    virtual u32 read(void* data, u32 size) = 0;
    virtual u32 write(const void* data, u32 size) = 0;

    // None for a file whose texts are in UTF-8.
    std::shared_ptr<TOldTexts> oldTexts;
};

#endif
