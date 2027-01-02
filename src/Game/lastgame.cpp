#include "lastgame.h"

#include "Platform/File.h"
#include "Platform/Folder.h"

#include "adventuremapwindow.h"
#include "advmgr.h"
#include "bitmap16.h"
#include "game.h"
#include "kb.h"
#include "kbwin.h"
#include "text_compare.h"
#include "textresource.h"
#include "wingraph.h"
#include "winmgr.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>

namespace last_game {

namespace {

const utf8::View FOLDER = ".\\GAMES\\";
// Not among the saved games, where every file is one of them.
const utf8::View NOTE = ".\\lastgame.dat";
// The first line of the file; a file with another one counts as none. The first
// version held one game, and its picture went to the end of the file.
const char MARK[] = "homm3 last games 2";
const char OLD_MARK[] = "homm3 last game 1";
const size_t PICTURE_SIZE = 3 * PICTURE_WIDTH * PICTURE_HEIGHT;
// More than the menu shows, for when some are deleted.
const size_t NOTED = 8;

std::string g_picture;

utf8::Text pathOf(utf8::View name)
{
    return FOLDER + name;
}

bool isSameFile(utf8::View one, utf8::View other)
{
    return compareIgnoringCase(one, other) == 0;
}

utf8::Text kindOf(const utf8::Text& file)
{
    return file.substr(std::min(file.rfind('.'), file.size()));
}

// As SaveGame tells them from the player's own names.
bool isAutosave(utf8::View file)
{
    return compareIgnoringCase(file, (*GameText)[GENERAL_TEXT_AUTOSAVE_NAME], 8) == 0;
}

// For each game its lines and the size of its picture, then the picture.
std::string packed(const std::vector<TLastGame>& games)
{
    std::string data = MARK;
    data += '\n';
    for (const TLastGame& game : games) {
        data += game.file.bytes() + '\n' + game.title.bytes() + '\n' + std::to_string(game.month) + '\n'
            + std::to_string(game.day) + '\n' + std::to_string(game.picture.size()) + '\n';
        data += game.picture;
    }
    return data;
}

bool takeLine(const std::string& data, size_t& at, std::string& line)
{
    const size_t end = data.find('\n', at);
    if (end == std::string::npos)
        return false;
    line = data.substr(at, end - at);
    at = end + 1;
    return true;
}

bool takeLine(const std::string& data, size_t& at, utf8::Text& line)
{
    std::string bytes;
    if (!takeLine(data, at, bytes))
        return false;
    line = utf8::Text::fromBytes(bytes);
    return true;
}

// Ends at the first game that is not whole.
std::vector<TLastGame> unpacked(const std::string& data)
{
    std::vector<TLastGame> games;
    size_t at = 0;
    std::string mark;
    if (!takeLine(data, at, mark) || (mark != MARK && mark != OLD_MARK))
        return games;
    std::string month;
    std::string day;
    TLastGame game;
    while (takeLine(data, at, game.file) && takeLine(data, at, game.title)
           && takeLine(data, at, month) && takeLine(data, at, day)) {
        size_t size = data.size() - at;
        std::string line;
        if (mark == MARK) {
            if (!takeLine(data, at, line))
                break;
            size = strtoul(line.c_str(), NULL, 10);
        }
        if (size > data.size() - at)
            break;
        game.month = atoi(month.c_str());
        game.day = atoi(day.c_str());
        game.picture = size == PICTURE_SIZE ? data.substr(at, size) : std::string();
        at += size;
        games.push_back(game);
    }
    return games;
}

std::string readFile(utf8::View path)
{
    std::string data;
    if (FILE* const file = platform::openFile(path, "rb")) {
        char part[4096];
        while (const size_t count = fread(part, 1, sizeof(part), file))
            data.append(part, count);
        fclose(file);
    }
    return data;
}

// Those that are still there.
std::vector<TLastGame> noted()
{
    std::vector<TLastGame> games = unpacked(readFile(NOTE));
    games.erase(std::remove_if(games.begin(), games.end(),
                               [](const TLastGame& game) {
                                   return game.file.empty()
                                       || !platform::fileExists(pathOf(game.file));
                               }),
                games.end());
    return games;
}

// The saved games of one player, the newest first.
std::vector<utf8::Text> savedGames()
{
    std::vector<std::pair<i32, utf8::Text>> files;
    for (const utf8::View pattern : { utf8::View("*.gm1"), utf8::View("*.cgm"), utf8::View("*.tgm") }) {
        platform::FoundFile found;
        const intptr_t search = platform::findFirst(pathOf(pattern), &found);
        if (search == -1)
            continue;
        do
            files.push_back(std::make_pair(found.time_write, found.name));
        while (platform::findNext(search, &found));
        platform::closeFind(search);
    }
    std::stable_sort(files.begin(), files.end(),
                     [](const std::pair<i32, utf8::Text>& one,
                        const std::pair<i32, utf8::Text>& other) { return one.first > other.first; });
    std::vector<utf8::Text> names;
    for (const std::pair<i32, utf8::Text>& file : files)
        names.push_back(file.second);
    return names;
}

}

std::vector<TLastGame> Read(size_t most)
{
    std::vector<TLastGame> all = noted();
    for (const utf8::Text& file : savedGames()) {
        if (std::any_of(all.begin(), all.end(),
                        [&](const TLastGame& game) { return isSameFile(game.file, file); }))
            continue;
        TLastGame game;
        game.file = file;
        game.title = file.substr(0, file.rfind('.'));
        all.push_back(game);
    }
    std::vector<TLastGame> games;
    for (const TLastGame& game : all) {
        if (games.size() == most)
            break;
        if (isAutosave(game.file)
            && std::any_of(games.begin(), games.end(), [&](const TLastGame& shown) {
                   return isAutosave(shown.file) && isSameFile(kindOf(shown.file), kindOf(game.file));
               }))
            continue;
        games.push_back(game);
    }
    return games;
}

void DrawPicture(const TLastGame& game, Bitmap16Bit* bitmap, i32 x, i32 y)
{
    const u8* from = reinterpret_cast<const u8*>(game.picture.data());
    for (i32 row = 0; row < PICTURE_HEIGHT; ++row) {
        u16* to = bitmap->GetMap(x, y + row);
        for (i32 column = 0; column < PICTURE_WIDTH; ++column, from += 3)
            *to++ = static_cast<u16>(RGBto16(from[0], from[1], from[2]));
    }
}

// The middle of the map, made smaller by taking the mean of nine pixels.
void TakePicture()
{
    if (!gpAdvManager->advWindow || !gpWindowManager->IsTopWindow(gpAdvManager->advWindow))
        return;
    const i32 STEP = 3;
    const Bitmap16Bit& screen = *gpWindowManager->screenBitmap;
    const i32 left = mapViewLeft() + (mapViewWidth() - STEP * PICTURE_WIDTH) / 2;
    const i32 top = (SCREEN_HEIGHT - 56 - STEP * PICTURE_HEIGHT) / 2;
    g_picture.clear();
    g_picture.reserve(PICTURE_SIZE);
    for (i32 row = 0; row < PICTURE_HEIGHT; ++row) {
        for (i32 column = 0; column < PICTURE_WIDTH; ++column) {
            i32 sum[3] = { 0, 0, 0 };
            for (i32 y = 0; y < STEP; ++y) {
                const u16* pixel = screen.GetMap(left + column * STEP, top + row * STEP + y);
                for (i32 x = 0; x < STEP; ++x) {
                    const u32 color = pixel[x];
                    const u32 masks[3] = { Bitmap16Bit::red_mask, Bitmap16Bit::green_mask,
                                           Bitmap16Bit::blue_mask };
                    for (i32 i = 0; i < 3; ++i)
                        sum[i] += static_cast<i32>((color & masks[i]) * 255 / masks[i]);
                }
            }
            for (i32 i = 0; i < 3; ++i)
                g_picture += static_cast<char>(sum[i] / (STEP * STEP));
        }
    }
}

void TakeLastPicture()
{
    g_picture.clear();
    TakePicture();
}

void Note(utf8::View file)
{
    if (gbRemoteOn || (!gbInCampaign && !gpGame->is_tutorial && giNumHumanPlayers != 1))
        return;
    TakePicture();
    TLastGame game;
    game.file = file;
    std::string title = gpGame->sMapHeader.Name.original().bytes();
    for (char& letter : title) {
        if (letter == '\n' || letter == '\r')
            letter = ' ';
    }
    game.title = utf8::Text::fromBytes(title);
    game.month = gpGame->month;
    game.day = (gpGame->week - 1) * DAYS_PER_WEEK + gpGame->day;
    game.picture = g_picture;
    std::vector<TLastGame> games = noted();
    games.erase(std::remove_if(games.begin(), games.end(),
                               [&](const TLastGame& old) { return isSameFile(old.file, game.file); }),
                games.end());
    games.insert(games.begin(), game);
    if (games.size() > NOTED)
        games.resize(NOTED);
    // Without it Continue takes the newest saved game.
    if (!platform::writeWholeFile(NOTE, packed(games)))
        platform::deleteFile(NOTE);
}

}
