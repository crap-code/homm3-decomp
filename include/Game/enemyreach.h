#ifndef HOMM3_ENEMYREACH_H
#define HOMM3_ENEMYREACH_H

#include "Platform/Utf8.h"
#include "fixed_ints.h"

class army;
class Bitmap16Bit;
class Bitmap816;

// Where the enemy stack under the pointer can go in one turn: "Enemy
// Movement" in Combat Options. The hexes it can walk or fly to are red, and
// one line goes round all that it can strike from them.
//
//        __________________
//       /   .  .  .  .  .  \      .  it can strike here
//      |  . :::::::::::::   |     :  it can go here
//      |  . :::::::: E ::   |     E  the enemy
//       \___.__.__.__.__.__/
//
// It shows the rules, not the plans of the computer player, and only what
// the player sees: hidden quicksand of the enemy is not taken into account.
namespace enemy_reach {

enum { REACH_NONE, REACH_MOVE, REACH_STRIKE };

// Fills one mark for each hex of the battlefield. A stack that can shoot
// strikes anywhere, and has no marks for that.
void Find(const army& stack, i32 viewer, u8* marks);

// The shape is that of one hex, as the original shades it.
void Draw(Bitmap16Bit& target, const u8* marks, const Bitmap816& shape);

// "13 Peasants, speed 3"
void Describe(const army& stack, utf8::Text& text);

}

#endif
