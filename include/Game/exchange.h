#ifndef HOMM3_EXCHANGE_H
#define HOMM3_EXCHANGE_H

#include <bitset>

#include "artifact.h"
#include "fixed_ints.h"

class armyGroup;
class hero;

// What the buttons in the middle of the window of two heroes do (swapmgr.h).
// Each does at once what the player can do there stack by stack and item by
// item. The window asks first who may give.
//
//     a stack       --> one of its kind, or else a free slot, or else it stays
//     an artifact   --> a free slot of its kind, or else the backpack, or else
//                       it stays
//
// A hero keeps at least one creature.
namespace exchange {

// The slots where a hero got an artifact. What it completes is not put together
// yet (hero::offerCombinationArtifactAssembly).
typedef std::bitset<kNumArtifactSlots> TSlots;

// False when nothing moved.
bool GiveStack(armyGroup& from, i32 slot, armyGroup& to);
// Everything that finds room. If nothing else stays, one creature does: of the
// kept slot, or for -1 the weakest.
bool GiveArmy(armyGroup& from, armyGroup& to, i32 keptSlot);
// Each stack keeps its slot.
void SwapArmies(armyGroup& first, armyGroup& second);

// For one that is on no hero. False when there is no room.
bool Place(const type_artifact& artifact, hero& to, TSlots& filled);
// The spell book and the catapult cannot be given.
bool CanGive(TArtifactSlot slot);
bool GiveWorn(hero& from, TArtifactSlot slot, hero& to, TSlots& filled);
bool GiveFromBackpack(hero& from, i32 index, hero& to, TSlots& filled);
// Those that are worn come first. The war machines stay too: they are part of
// the army that a hero leads, and can be given one by one.
void GiveArtifacts(hero& from, hero& to, TSlots& filled);
// Each keeps its slot, and each backpack its order.
void SwapArtifacts(hero& first, hero& second, TSlots& filledFirst, TSlots& filledSecond);

}

#endif
