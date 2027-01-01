#ifndef HOMM3_RECRUITORDER_H
#define HOMM3_RECRUITORDER_H

#include <vector>

#include "armygrp.h"
#include "fixed_ints.h"
#include "struct.h"

class hero;
class town;

// The creatures chosen in a town's castle window (castlepanel.h), bought all at
// once. It does only what the player can do there dwelling by dwelling:
//
//     a creature --> the garrison, with its kind or in a free slot,
//                    or else the same with the player's visiting hero
//
// Between the two the player can move stacks freely, so a creature that only the
// hero has room for could be recruited in the original too. Nothing is chosen
// that cannot be paid or finds no room, all others together.
class TRecruitOrder {
public:
    // The dwellings of a town, and the Dungeon's Portal of Summoning.
    enum { ROW_COUNT = kNumCreatureTypesPerTown + 1 };
    enum EPlace { NOWHERE, GARRISON, VISITING_HERO };

    struct TBought {
        TCreatureType type;
        i32 count;
    };

    explicit TRecruitOrder(town& place);

    // False for a dwelling that is not built.
    bool IsOffered(i32 row) const { return m_rows[row].stock != NULL; }
    TCreatureType Type(i32 row) const { return m_rows[row].type; }
    i32 Stock(i32 row) const { return m_rows[row].stock ? *m_rows[row].stock : 0; }
    i32 Chosen(i32 row) const { return m_rows[row].chosen; }
    bool IsEmpty() const;

    // The strongest first, as many as can be paid.
    void Suggest();
    // One more or less. False when that cannot be.
    bool Add(i32 row, i32 step);
    bool CanAdd(i32 row, i32 step) const;
    // As many as can be, or none if that many are chosen.
    void AllOrNone(i32 row);
    // Takes back what can no longer be had, after a purchase elsewhere.
    void Fit();

    // For one of these at least, beside all others that are chosen.
    bool HasRoom(i32 row) const;
    EPlace PlaceOf(i32 row) const;
    const hero* VisitingHero() const { return m_visitor; }

    // For NULL all rows.
    void Cost(i32 (&cost)[NUM_RESOURCES], const i32* row = NULL) const;
    // Pays and recruits, and chooses nothing then.
    std::vector<TBought> Buy();

private:
    struct TRow {
        TCreatureType type = eCreatureNone;
        i16* stock = NULL;
        i32 chosen = 0;
    };

    // All chosen ones, and at least one of a row. False if one finds no room.
    bool place(armyGroup& garrison, armyGroup* visitors, i32 row, EPlace (&places)[ROW_COUNT]) const;
    bool findPlaces(i32 row, EPlace (&places)[ROW_COUNT]) const;
    // Beside what is chosen of the others.
    i32 most(i32 row) const;

    town& m_town;
    hero* m_visitor;
    TRow m_rows[ROW_COUNT];
    // From the strongest to the weakest.
    i32 m_strongest[ROW_COUNT];
};

#endif
