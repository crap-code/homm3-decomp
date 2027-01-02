// Saved games of version 42, which the original and this port wrote before
// their texts became UTF-8. They are read and never written: saving such a
// game again makes one of the current version.
//
// The records are those of today. Only these differ:
//
//   field                      version 42              now
//   after the product          32 unused bytes         -
//   the name of the save       351 bytes               length:i32, bytes
//   game::saveString, town     length:i16, bytes       length:i32, bytes
//   the name of a hero         13 bytes                length:i32, bytes
//   the encoding of a text     the map's code page     UTF-8
//
// The file does not name the page. Its map does, or the texts of the header
// tell it, so the header is read twice:
//
//   infile --TOldSaveHeader--> records, and their texts as samples
//               | bytes
//               +------------> records again, with the page
//                              the rest of infile, with the page
#ifndef HOMM3_OLDSAVE_H
#define HOMM3_OLDSAVE_H

#include <memory>
#include <string>
#include <vector>

#include "abstractfile.h"
#include "maptext.h"

namespace old_save {

const i32 VERSION = 42;

// The texts of a game whose page is not known yet.
class TSamples : public TOldTexts {
public:
    virtual utf8::Text decode(const std::string& bytes);
    // What the texts are written in, when the map was this one.
    std::shared_ptr<TOldTexts> Texts(const TMapOfText& map) const;

private:
    std::vector<std::string> m_samples;  // those that are not in ASCII
};

// Reads a file and keeps the bytes, to read them once more.
class THeaderBytes : public TAbstractFile {
public:
    explicit THeaderBytes(TAbstractFile* file) : m_file(file), m_at(0) {}
    virtual u32 read(void* data, u32 size);
    virtual u32 write(const void*, u32) { return 0; }
    void Rewind();

private:
    TAbstractFile* m_file;  // none while the kept bytes are read
    std::string m_bytes;
    size_t m_at;
};

// Texts of the older kinds, from a file that has oldTexts.
i32 ReadString16(TAbstractFile* infile, utf8::Text& text);
utf8::Text ReadFixed(TAbstractFile* infile, size_t size);

}

#endif
