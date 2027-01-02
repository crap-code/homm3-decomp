#ifndef HOMM3_LASTGAME_H
#define HOMM3_LASTGAME_H

#include <string>
#include <vector>

#include "Platform/Utf8.h"
#include "fixed_ints.h"

class Bitmap16Bit;

// The games that were saved last, for Continue and the panels below it in the
// main menu. The file lastgame.dat in the player's folder tells of them, the
// newest first. Nothing else reads the file, and the saved games know nothing of
// it: one that it does not name has no date and no picture.
//
//     adventure map --TakePicture--> picture --+
//     SaveGame ------Note---------------------> lastgame.dat --+
//     GAMES ---- the other saved games, by their time ---------+--Read--> main menu
//
// A game of several players needs their names first, and is left out.
namespace last_game {

const i32 PICTURE_WIDTH = 108;
const i32 PICTURE_HEIGHT = 68;

struct TLastGame {
    utf8::Text file;   // empty if there is none
    utf8::Text title;
    i32 month = 0;      // 0 if nobody knows
    i32 day = 0;        // 1 to 28
    std::string picture;  // three bytes for each pixel, or empty
};

// So many at most, the last one first. Of the autosaves of one kind of game only
// the newest counts: the turn's start and its end are nearly the same.
std::vector<TLastGame> Read(size_t most);
// Draws the picture, which must be there.
void DrawPicture(const TLastGame& game, Bitmap16Bit* bitmap, i32 x, i32 y);

// The adventure map is on the screen, and nothing on it.
void TakePicture();
// The adventure map goes: takes its picture for the save of a campaign's won
// scenario, and never leaves that of another game.
void TakeLastPicture();
// The running game was saved under this name.
void Note(utf8::View file);

}

#endif
