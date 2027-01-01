#include "exchange.h"

#include <utility>

#include "armygrp.h"
#include "creaturetype.h"
#include "hero.h"

namespace exchange {

namespace {

const i32 SLOTS = armyGroup::ARMY_GROUP_SLOT_COUNT;

// The slot for a stack of this kind, or -1.
i32 roomFor(const armyGroup& army, TCreatureType type)
{
    for (i32 i = 0; i < SLOTS; ++i) {
        if (army.armies[i] == type)
            return i;
    }
    for (i32 i = 0; i < SLOTS; ++i) {
        if (army.armies[i] == eCreatureNone)
            return i;
    }
    return -1;
}

void add(armyGroup& army, i32 slot, TCreatureType type, i32 count)
{
    if (army.armies[slot] == eCreatureNone)
        army.numTroops[slot] = 0;
    army.armies[slot] = type;
    army.numTroops[slot] += count;
}

void take(armyGroup& army, i32 slot, i32 count)
{
    army.numTroops[slot] -= count;
    if (army.numTroops[slot] <= 0) {
        army.armies[slot] = eCreatureNone;
        army.numTroops[slot] = 0;
    }
}

i32 weakestSlot(const armyGroup& army)
{
    i32 weakest = -1;
    for (i32 i = 0; i < SLOTS; ++i) {
        if (army.armies[i] != eCreatureNone
            && (weakest < 0
                || akCreatureTypeTraits[army.armies[i]].AI_value
                    < akCreatureTypeTraits[army.armies[weakest]].AI_value))
            weakest = i;
    }
    return weakest;
}

bool isWarMachine(TArtifactSlot slot)
{
    return slot >= eArtifactSlotWarMachine1 && slot <= eArtifactSlotWarMachine4;
}

bool goesWithAll(TArtifactSlot slot)
{
    return CanGive(slot) && !isWarMachine(slot);
}

// The first slot that takes it, or the backpack.
bool equipAnywhere(const type_artifact& artifact, hero& to, TSlots& filled)
{
    for (i32 i = const_first_artifact_slot; i < kNumArtifactSlots; ++i) {
        if (to.equip_artifact(artifact, static_cast<TArtifactSlot>(i))) {
            filled[i] = true;
            return true;
        }
    }
    return false;
}

}

bool GiveStack(armyGroup& from, i32 slot, armyGroup& to)
{
    const TCreatureType type = from.armies[slot];
    if (type == eCreatureNone)
        return false;
    const i32 count = from.numTroops[slot] - (from.GetNumArmies() == 1);
    const i32 room = roomFor(to, type);
    if (count <= 0 || room < 0)
        return false;
    add(to, room, type, count);
    take(from, slot, count);
    return true;
}

bool GiveArmy(armyGroup& from, armyGroup& to, i32 keptSlot)
{
    if (keptSlot < 0 || from.armies[keptSlot] == eCreatureNone)
        keptSlot = weakestSlot(from);
    if (keptSlot < 0)
        return false;
    // The stack that one may have to stay of is the last to go, so that
    // GiveStack keeps it.
    bool moved = false;
    for (i32 i = 0; i < SLOTS; ++i) {
        if (i != keptSlot)
            moved |= GiveStack(from, i, to);
    }
    return GiveStack(from, keptSlot, to) || moved;
}

void SwapArmies(armyGroup& first, armyGroup& second)
{
    std::swap(first.armies, second.armies);
    std::swap(first.numTroops, second.numTroops);
}

bool Place(const type_artifact& artifact, hero& to, TSlots& filled)
{
    return equipAnywhere(artifact, to, filled) || to.add_to_backpack(artifact);
}

bool CanGive(TArtifactSlot slot)
{
    return slot != eArtifactSlotSpellbook && slot != eArtifactSlotWarMachine4;
}

bool GiveWorn(hero& from, TArtifactSlot slot, hero& to, TSlots& filled)
{
    const type_artifact artifact = from.get_artifact(slot);
    if (artifact.type == eArtifactNone || !CanGive(slot) || !Place(artifact, to, filled))
        return false;
    from.remove_artifact(slot);
    return true;
}

bool GiveFromBackpack(hero& from, i32 index, hero& to, TSlots& filled)
{
    const type_artifact artifact = from.get_backpack(index);
    if (artifact.type == eArtifactNone || !Place(artifact, to, filled))
        return false;
    from.remove_backpack_artifact(static_cast<i16>(index));
    return true;
}

void GiveArtifacts(hero& from, hero& to, TSlots& filled)
{
    for (i32 i = const_first_artifact_slot; i < kNumArtifactSlots; ++i) {
        const TArtifactSlot slot = static_cast<TArtifactSlot>(i);
        if (goesWithAll(slot))
            GiveWorn(from, slot, to, filled);
    }
    // The rest moves up into the place of one that went.
    for (i32 i = 0; i <= from.get_last_backpack_index();) {
        if (!GiveFromBackpack(from, i, to, filled))
            ++i;
    }
}

void SwapArtifacts(hero& first, hero& second, TSlots& filledFirst, TSlots& filledSecond)
{
    hero* const heroes[] = { &first, &second };
    TSlots* const filled[] = { &filledFirst, &filledSecond };
    // All come off before any goes on: an assembled artifact takes the slots of
    // its parts.
    type_artifact worn[2][kNumArtifactSlots];
    for (i32 side = 0; side < 2; ++side) {
        for (i32 i = const_first_artifact_slot; i < kNumArtifactSlots; ++i) {
            const TArtifactSlot slot = static_cast<TArtifactSlot>(i);
            worn[side][i].type = eArtifactNone;
            if (!goesWithAll(slot))
                continue;
            worn[side][i] = heroes[side]->get_artifact(slot);
            heroes[side]->remove_artifact(slot);
        }
    }
    first.swap_backpacks(second);
    for (i32 side = 0; side < 2; ++side) {
        hero& to = *heroes[1 - side];
        TSlots& slots = *filled[1 - side];
        for (i32 i = const_first_artifact_slot; i < kNumArtifactSlots; ++i) {
            const type_artifact& artifact = worn[side][i];
            if (artifact.type == eArtifactNone)
                continue;
            if (to.equip_artifact(artifact, static_cast<TArtifactSlot>(i)))
                slots[i] = true;
            // The slots of two heroes are alike. Should one not fit all the
            // same, nothing is lost.
            else if (!Place(artifact, to, slots))
                Place(artifact, *heroes[side], *filled[side]);
        }
    }
}

}
