#include "recruitorder.h"

#include <algorithm>

#include "creaturetype.h"
#include "game.h"
#include "hero.h"
#include "town.h"

TRecruitOrder::TRecruitOrder(town& place) : m_town(place), m_visitor(NULL)
{
    for (i32 i = 0; i < kNumCreatureTypesPerTown; ++i) {
        const i32 upgraded = i + kNumCreatureTypesPerTown;
        const i32 dwelling = place.HasBuilding(DWELLING_0_ID + upgraded, true) ? upgraded : i;
        m_rows[i].type = gDwellingType[place.townType][dwelling];
        if (place.HasBuilding(DWELLING_0_ID + dwelling, true))
            m_rows[i].stock = &place.population[dwelling];
    }
    if (place.townType == eTownDungeon && place.HasBuilding(const_portal_of_summoning, false)
        && place.summoningType != eCreatureNone) {
        m_rows[kNumCreatureTypesPerTown].type = place.summoningType;
        m_rows[kNumCreatureTypesPerTown].stock = &place.summoningPopulation;
    }
    if (place.occupyingHero != eHeroNone) {
        hero* const visitor = gpGame->GetHero(place.occupyingHero);
        // An ally's hero takes nothing.
        if (visitor->playerOwner == place.playerOwner)
            m_visitor = visitor;
    }

    for (i32 i = 0; i < ROW_COUNT; ++i)
        m_strongest[i] = i;
    std::stable_sort(m_strongest, m_strongest + ROW_COUNT, [this](i32 first, i32 second) {
        if (!IsOffered(first) || !IsOffered(second))
            return IsOffered(first) && !IsOffered(second);
        const TCreatureTypeTraits& one = akCreatureTypeTraits[Type(first)];
        const TCreatureTypeTraits& other = akCreatureTypeTraits[Type(second)];
        return one.level != other.level ? one.level > other.level : one.AI_value > other.AI_value;
    });
}

bool TRecruitOrder::IsEmpty() const
{
    return std::all_of(m_rows, m_rows + ROW_COUNT, [](const TRow& row) { return row.chosen == 0; });
}

void TRecruitOrder::Cost(i32 (&cost)[NUM_RESOURCES], const i32* row) const
{
    std::fill(cost, cost + NUM_RESOURCES, 0);
    for (i32 i = 0; i < ROW_COUNT; ++i) {
        if (!m_rows[i].chosen || (row && *row != i))
            continue;
        for (i32 resource = 0; resource < NUM_RESOURCES; ++resource)
            cost[resource] += m_rows[i].chosen * akCreatureTypeTraits[Type(i)].cost[resource];
    }
}

// Those that the hero already has come last: when the garrison has no slot left
// for them, they always find room there.
bool TRecruitOrder::place(armyGroup& garrison, armyGroup* visitors, i32 row,
                          EPlace (&places)[ROW_COUNT]) const
{
    std::fill(places, places + ROW_COUNT, NOWHERE);
    bool hasAll = true;
    for (i32 pass = 0; pass < 2; ++pass) {
        for (i32 i : m_strongest) {
            const i32 count = i == row ? std::max(m_rows[i].chosen, 1) : m_rows[i].chosen;
            if (!IsOffered(i) || !count || places[i] != NOWHERE)
                continue;
            const TCreatureType type = Type(i);
            const bool isWithHero = visitors
                && std::find(visitors->armies, visitors->armies + armyGroup::ARMY_GROUP_SLOT_COUNT, type)
                    != visitors->armies + armyGroup::ARMY_GROUP_SLOT_COUNT;
            if (pass == 0 && isWithHero)
                continue;
            if (garrison.CanJoin(type)) {
                garrison.Add(type, count);
                places[i] = GARRISON;
            } else if (visitors && visitors->CanJoin(type)) {
                visitors->Add(type, count);
                places[i] = VISITING_HERO;
            } else {
                hasAll = false;
            }
        }
    }
    return hasAll;
}

// Tries it on copies.
bool TRecruitOrder::findPlaces(i32 row, EPlace (&places)[ROW_COUNT]) const
{
    armyGroup garrison = m_town.get_army();
    if (!m_visitor)
        return place(garrison, NULL, row, places);
    armyGroup visitors = m_visitor->heroArmy;
    return place(garrison, &visitors, row, places);
}

bool TRecruitOrder::HasRoom(i32 row) const
{
    EPlace places[ROW_COUNT];
    return findPlaces(row, places);
}

TRecruitOrder::EPlace TRecruitOrder::PlaceOf(i32 row) const
{
    EPlace places[ROW_COUNT];
    findPlaces(row, places);
    return places[row];
}

i32 TRecruitOrder::most(i32 row) const
{
    if (!Stock(row) || !HasRoom(row))
        return 0;
    i32 all[NUM_RESOURCES];
    i32 own[NUM_RESOURCES];
    Cost(all);
    Cost(own, &row);
    i32 count = Stock(row);
    for (i32 i = 0; i < NUM_RESOURCES; ++i) {
        const i32 price = akCreatureTypeTraits[Type(row)].cost[i];
        if (price > 0)
            count = std::min(count, (gpCurPlayer->resources[i] - all[i] + own[i]) / price);
    }
    return std::max(count, 0);
}

bool TRecruitOrder::CanAdd(i32 row, i32 step) const
{
    const i32 wanted = Chosen(row) + step;
    return step < 0 ? wanted >= 0 : wanted <= most(row);
}

bool TRecruitOrder::Add(i32 row, i32 step)
{
    if (!CanAdd(row, step))
        return false;
    m_rows[row].chosen += step;
    return true;
}

void TRecruitOrder::AllOrNone(i32 row)
{
    const i32 all = most(row);
    m_rows[row].chosen = m_rows[row].chosen == all ? 0 : all;
}

void TRecruitOrder::Suggest()
{
    for (TRow& row : m_rows)
        row.chosen = 0;
    for (i32 row : m_strongest)
        m_rows[row].chosen = most(row);
}

// The strongest keep theirs.
void TRecruitOrder::Fit()
{
    i32 before[ROW_COUNT];
    for (i32 i = 0; i < ROW_COUNT; ++i) {
        before[i] = m_rows[i].chosen;
        m_rows[i].chosen = 0;
    }
    for (i32 row : m_strongest) {
        if (before[row])
            m_rows[row].chosen = std::min(before[row], most(row));
    }
}

std::vector<TRecruitOrder::TBought> TRecruitOrder::Buy()
{
    std::vector<TBought> bought;
    Fit();
    i32 cost[NUM_RESOURCES];
    Cost(cost);
    EPlace places[ROW_COUNT];
    place(m_town.get_army(), m_visitor ? &m_visitor->heroArmy : NULL, -1, places);
    for (i32 row : m_strongest) {
        if (places[row] == NOWHERE)
            continue;
        bought.push_back({ Type(row), m_rows[row].chosen });
        *m_rows[row].stock -= static_cast<i16>(m_rows[row].chosen);
        m_rows[row].chosen = 0;
    }
    for (i32 i = 0; i < NUM_RESOURCES; ++i)
        gpCurPlayer->resources[i] -= cost[i];
    return bought;
}
