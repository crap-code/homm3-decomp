#ifndef HOMM3_LASTGAME_H
#define HOMM3_LASTGAME_H

#include <string>

#include "fixed_ints.h"

class Bitmap16Bit;

// The game that was saved last, for Continue in the main menu. The file
// lastgame.dat in the player's folder holds it. Nothing else reads the file,
// and without it the newest saved game counts, with no date and no picture.
//
//     adventure map --TakePicture--> picture --+
//     SaveGame ------Note---------------------> lastgame.dat --Read--> main menu
//
// A game of several players needs their names first, and is left out.
namespace last_game {

const i32 PICTURE_WIDTH = 108;
const i32 PICTURE_HEIGHT = 68;

struct TLastGame {
    std::string file;   // empty if there is none
    std::string title;
    i32 month = 0;      // 0 if nobody knows
    i32 day = 0;        // 1 to 28
    std::string picture;  // three bytes for each pixel, or empty
};

TLastGame Read();
// Draws the picture, which must be there.
void DrawPicture(const TLastGame& game, Bitmap16Bit* bitmap, i32 x, i32 y);

// The adventure map is on the screen, and nothing on it.
void TakePicture();
// The running game was saved under this name.
void Note(const char* file);

}

#endif
