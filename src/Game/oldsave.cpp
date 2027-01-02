#include "oldsave.h"

#include <string.h>
#include <algorithm>

#include "TextImport/Encoding.h"
#include "herotraits.h"
#include "map_input.h"
#include "town.h"

namespace old_save {

namespace {

// A hero or a town that the map does not name has its name from the game's own
// tables, in the page of the game's language and not in that of the map.
bool isNameOfGame(utf8::View text)
{
    for (const THeroTraits& hero : akHeroTraits)
        if (hero.m_name && hero.m_name == text)
            return true;
    for (const auto& names : gTownNames)
        for (const utf8::View& name : names)
            if (name && name == text)
                return true;
    return false;
}

class TPageTexts : public TOldTexts {
public:
    explicit TPageTexts(i32 page) : m_page(page) {}

    virtual utf8::Text decode(const std::string& bytes)
    {
        // Also the names of files that the port wrote in UTF-8.
        if (const utf8::View text = utf8::View::parse(bytes.c_str()))
            return text;
        for (const i32 page : { codepage::CENTRAL_EUROPE, codepage::CYRILLIC, codepage::WESTERN,
                                codepage::SIMPLIFIED_CHINESE, codepage::TRADITIONAL_CHINESE }) {
            const utf8::Text name = codepage::decode(bytes, page);
            if (isNameOfGame(name))
                return name;
        }
        return codepage::decode(bytes, m_page);
    }

private:
    const i32 m_page;
};

}

utf8::Text TSamples::decode(const std::string& bytes)
{
    if (const utf8::View text = utf8::View::parse(bytes.c_str()))
        return text;
    m_samples.push_back(bytes);
    return codepage::decode(bytes, codepage::WESTERN);
}

std::shared_ptr<TOldTexts> TSamples::Texts(const TMapOfText& map) const
{
    // The importer reads the whole map, and most games need none.
    i32 page = m_samples.empty() || map.file.empty() ? 0 : mapImporter(map).codePage();
    utf8::Text why;
    if (!page && !m_samples.empty())
        page = codepage::detect(m_samples, why);
    if (!page || page == codepage::UTF8)
        page = codepage::systemDefault();
    return std::make_shared<TPageTexts>(page);
}

u32 THeaderBytes::read(void* data, u32 size)
{
    if (m_file) {
        const u32 count = m_file->read(data, size);
        if (static_cast<i32>(count) > 0)
            m_bytes.append(static_cast<const char*>(data), count);
        return count;
    }
    const u32 count = static_cast<u32>(std::min<size_t>(size, m_bytes.size() - m_at));
    memcpy(data, m_bytes.data() + m_at, count);
    m_at += count;
    return count;
}

void THeaderBytes::Rewind()
{
    m_file = NULL;
    m_at = 0;
}

i32 ReadString16(TAbstractFile* infile, utf8::Text& text)
{
    i16 size;
    if (infile->read(&size, sizeof(size)) != sizeof(size))
        return -1;
    std::string bytes(std::max<i32>(size, 0), '\0');
    if (!bytes.empty() && infile->read(bytes.data(), bytes.size()) != bytes.size())
        return -1;
    text = infile->oldTexts->decode(bytes.c_str());
    return size;
}

utf8::Text ReadFixed(TAbstractFile* infile, size_t size)
{
    std::string bytes(size, '\0');
    infile->read(bytes.data(), size);
    return infile->oldTexts->decode(bytes.c_str());
}

}
