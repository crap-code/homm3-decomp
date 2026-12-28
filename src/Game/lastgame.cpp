#include "lastgame.h"

#include "Platform/File.h"
#include "Platform/Folder.h"

#include "adventuremapwindow.h"
#include "advmgr.h"
#include "bitmap16.h"
#include "game.h"
#include "kb.h"
#include "kbwin.h"
#include "wingraph.h"
#include "winmgr.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace last_game {

namespace {

const char FOLDER[] = ".\\GAMES\\";
// Not among the saved games, where every file is one of them.
const char NOTE[] = ".\\lastgame.dat";
// The first line of the file; a file with another one counts as none.
const char MARK[] = "homm3 last game 1";
const size_t PICTURE_SIZE = 3 * PICTURE_WIDTH * PICTURE_HEIGHT;

std::string g_picture;

std::string pathOf(const std::string& name)
{
    return FOLDER + name;
}

// The lines, then the picture.
std::string packed(const TLastGame& game)
{
    std::string data = MARK;
    data += '\n' + game.file + '\n' + game.title + '\n';
    data += std::to_string(game.month) + '\n' + std::to_string(game.day) + '\n';
    return data + game.picture;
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

bool unpacked(const std::string& data, TLastGame& game)
{
    size_t at = 0;
    std::string mark;
    std::string month;
    std::string day;
    if (!takeLine(data, at, mark) || mark != MARK || !takeLine(data, at, game.file)
        || !takeLine(data, at, game.title) || !takeLine(data, at, month)
        || !takeLine(data, at, day))
        return false;
    game.month = atoi(month.c_str());
    game.day = atoi(day.c_str());
    if (data.size() - at == PICTURE_SIZE)
        game.picture = data.substr(at);
    return true;
}

std::string readFile(const std::string& path)
{
    std::string data;
    if (FILE* const file = platform::openFile(path.c_str(), "rb")) {
        char part[4096];
        while (const size_t count = fread(part, 1, sizeof(part), file))
            data.append(part, count);
        fclose(file);
    }
    return data;
}

// The newest of one player's saved games.
TLastGame newest()
{
    TLastGame game;
    i32 newestTime = 0;
    for (const char* pattern : { "*.gm1", "*.cgm", "*.tgm" }) {
        platform::FoundFile found;
        const intptr_t search = platform::findFirst(pathOf(pattern).c_str(), &found);
        if (search == -1)
            continue;
        do {
            if (!game.file.empty() && found.time_write <= newestTime)
                continue;
            game.file = found.name;
            newestTime = found.time_write;
        } while (platform::findNext(search, &found));
        platform::closeFind(search);
    }
    game.title = game.file.substr(0, game.file.rfind('.'));
    return game;
}

}

TLastGame Read()
{
    TLastGame game;
    if (unpacked(readFile(NOTE), game) && !game.file.empty()
        && platform::fileExists(pathOf(game.file).c_str()))
        return game;
    return newest();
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

void Note(const char* file)
{
    if (gbRemoteOn || (!gbInCampaign && !gpGame->is_tutorial && giNumHumanPlayers != 1))
        return;
    TakePicture();
    TLastGame game;
    game.file = file;
    game.title = gpGame->sMapHeader.Name.original();
    for (char& letter : game.title) {
        if (letter == '\n' || letter == '\r')
            letter = ' ';
    }
    game.month = gpGame->month;
    game.day = (gpGame->week - 1) * DAYS_PER_WEEK + gpGame->day;
    game.picture = g_picture;
    // Without it Continue takes the newest saved game.
    if (!platform::writeWholeFile(NOTE, packed(game)))
        platform::deleteFile(NOTE);
}

}
