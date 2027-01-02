// An open map or campaign and its importer travel together. Save readers
// only take a TAbstractFile and cannot call these text readers.
#ifndef HOMM3_MAP_INPUT_H
#define HOMM3_MAP_INPUT_H

#include "TextImport/Map.h"
#include "map_io.h"
#include "maptext.h"

textimport::Map mapImporter(const TMapOfText& map);

// A map of a list, of which only the header is read.
struct TListedMap {
    TMapOfText map;
    textimport::Map (*importer)(const TMapOfText& map);  // mapImporter
    bool imported = false;  // its header has a text that is not in ASCII
};

struct TMapInput {
    TAbstractFile* file;
    textimport::Map text;
    // In place of text, for a list of many maps: an importer reads the whole
    // file, so it is made at the first text that is not in ASCII.
    TListedMap* listed = nullptr;

    utf8::Text decode(std::string bytes) const
    {
        if (listed && !language::maptext::isAscii(bytes)) {
            listed->imported = true;
            return listed->importer(listed->map).decode(std::move(bytes));
        }
        return text.decode(std::move(bytes));
    }

    utf8::Text readString() const
    {
        std::string bytes;
        read_bytes32(file, bytes);
        return decode(std::move(bytes));
    }

    // The scenario header and objects report a short transfer. The
    // length returned to their callers is the length before import.
    i32 readString(MapText& value) const
    {
        std::string bytes;
        const i32 size = read_bytes32(file, bytes);
        if (size >= 0)
            value = decode(std::move(bytes));
        return size;
    }
};

#endif
