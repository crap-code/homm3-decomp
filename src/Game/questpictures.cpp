#include "questpictures.h"

#include <algorithm>

#include "Platform/Gamepad.h"

#include "advmgr.h"
#include "bitmap16.h"
#include "bitmap816.h"
#include "border.h"
#include "button.h"
#include "creaturetype.h"
#include "findpath.h"
#include "font.h"
#include "game.h"
#include "gamepad.h"
#include "hero.h"
#include "herodefs.h"
#include "hintline.h"
#include "inputmgr.h"
#include "itempicture.h"
#include "kb.h"
#include "language.h"
#include "message.h"
#include "misc.h"
#include "mapcell.h"
#include "mousemgr.h"
#include "optionparts.h"
#include "owntext.h"
#include "resourcemanager.h"
#include "seerhut.h"
#include "slider.h"
#include "soundmgr.h"
#include "wingraph.h"
#include "winmgr.h"

// Something that a quest asks for.
struct TQuestGoal {
    TItemPicture picture;
    std::string count;
    // The number stands below the picture, and not on it.
    bool countBelow = false;
    // A thin dark line around a picture that is a rectangle.
    bool framed = false;

    // The picture as large as its place in the row lets it be. It is kept, and
    // its light with it, for each step of the slider draws it again.
    const TItemPicture& Fitted(i32 width, i32 height) const
    {
        if (fitted.IsEmpty() || width != fittedWidth || height != fittedHeight) {
            fitted = picture.Within(width, height);
            fittedWidth = width;
            fittedHeight = height;
        }
        return fitted;
    }

private:
    mutable TItemPicture fitted;
    mutable i32 fittedWidth = 0;
    mutable i32 fittedHeight = 0;
};

const i32 NO_ROUTE = -1;

struct TQuestEntry {
    // The original's line of the log.
    std::string sentence;
    // In its place where there are more things than it has room for.
    std::string brief;
    std::vector<TQuestGoal> goals;
    TItemPicture place;
    type_quest* quest = NULL;
    // Of the hero who could finish it now, and the days until they are there:
    // 0 is today, NO_ROUTE where no way leads there on foot or in their boat.
    TItemPicture hero;
    i32 travelDays = NO_ROUTE;
    i32 object = -1;
    // Turns; below 0 it is over.
    bool hasLimit = false;
    i32 daysLeft = 0;
    bool ready = false;
};

namespace {

const char* const PARCHMENT = "QuestLog.pcx";

const i32 ROW_LEFT = 41;
const i32 ROW_TOP = 115;
const i32 ROW_STEP = 68;
const i32 ROW_WIDTH = 290;
const i32 ROW_HEIGHT = 63;
// All from the row's corner.
const i32 PLACE_MIDDLE = 35;
const i32 TEXT_LEFT = 76;
const i32 TEXT_WIDTH = 126;
const i32 GOALS_RIGHT = 282;
const i32 GOALS_WIDTH = 78;
// A row with more things, or with a sentence that is too long.
const i32 SHORT_TEXT_WIDTH = 92;
const i32 WIDE_GOALS_WIDTH = 112;
const i32 MOST_LINES = 3;
const i32 LATE_DAYS = 7;

u16 shade(i32 red, i32 green, i32 blue)
{
    return static_cast<u16>(RGBto16(red, green, blue));
}

u16 ink() { return shade(70, 30, 16); }

// The letters of the small font in one color, without their black shadow, as if
// written on the parchment.
void write(Bitmap16Bit& to, const char* text, i32 x, i32 y, i32 width, i32 height, u16 color, u32 justify)
{
    if (width <= 0 || height <= 0)
        return;
    const u16 nothing = shade(255, 0, 255);
    Bitmap16Bit letters(width, height);
    letters.FillRect(0, 0, width, height, nothing);
    smallFont->DrawBoundedString(text, &letters, 0, 0, width, height, font::WHITE, justify);
    for (i32 row = 0; row < height; ++row) {
        for (i32 column = 0; column < width; ++column) {
            const u16 dot = *letters.GetMap(column, row);
            const bool isLetter = dot != nothing
                && (dot & PixelFormat.green) * 2 > PixelFormat.green;
            if (isLetter)
                *to.GetMap(x + column, y + row) = color;
        }
    }
}

i32 lineHeight()
{
    return smallFont->fs.height;
}

TQuestGoal goalOf(const char* sprite, i32 frame, i32 count, bool framed, bool countBelow)
{
    TQuestGoal goal;
    goal.picture = TItemPicture::OfIcon(sprite, frame);
    if (!framed)
        goal.picture = goal.picture.Cropped();
    if (count > 0)
        goal.count = format_string("%d", count);
    goal.framed = framed;
    goal.countBelow = countBelow;
    return goal;
}

TQuestGoal portraitOf(THeroID id)
{
    TQuestGoal goal;
    goal.picture = TItemPicture::OfBitmap(akHeroTraits[gpGame->GetHero(id)->portrait].m_small_portrait_name);
    goal.framed = true;
    return goal;
}

std::vector<TQuestGoal> goalsOf(const type_quest& quest)
{
    std::vector<TQuestGoal> goals;
    switch (quest.get_type()) {
    case eQuestAchieveExperienceLevel:
        goals.push_back(goalOf("pskil42.def", PRIMARY_ICON_EXPERIENCE,
                               static_cast<const type_experience_quest&>(quest).m_requiredLevel, true, true));
        break;
    case eQuestAchievePrimarySkillLevel: {
        const type_skill_quest& skills = static_cast<const type_skill_quest&>(quest);
        // The small pictures of this size have the knowledge behind the others.
        const i32 KNOWLEDGE_FRAME = 5;
        for (i32 i = 0; i < kNumPrimarySkills; ++i) {
            if (skills.m_requiredSkills[i] > 0)
                goals.push_back(goalOf("pskil42.def", i == ePriSkillKnowledge ? KNOWLEDGE_FRAME : i,
                                       skills.m_requiredSkills[i], true, true));
        }
        break;
    }
    case eQuestDefeatHero: {
        const THeroID target = static_cast<const type_defeat_hero_quest&>(quest).m_targetHero;
        if (target != eHeroNone)
            goals.push_back(portraitOf(target));
        break;
    }
    case eQuestDefeatMonster: {
        const TCreatureType monster = static_cast<const type_monster_quest&>(quest).m_creatureType;
        if (monster >= 0)
            goals.push_back(goalOf("twcrport.def", monster + CREATURE_PORTRAIT_FIRST_FRAME, 0, true, false));
        break;
    }
    case eQuestBringArtifacts:
        for (TArtifact artifact : static_cast<const type_artifact_quest&>(quest).m_artifacts)
            goals.push_back(goalOf("artifact.def", artifact, 0, false, false));
        break;
    case eQuestBringCreatures: {
        const type_creature_quest& creatures = static_cast<const type_creature_quest&>(quest);
        // The large portraits are for one or two.
        const char* const pictures = creatures.m_types.size() > 2 ? "cprsmall.def" : "twcrport.def";
        for (size_t i = 0; i < creatures.m_types.size(); ++i)
            goals.push_back(goalOf(pictures, creatures.m_types[i] + CREATURE_PORTRAIT_FIRST_FRAME,
                                   creatures.m_counts[i], true, false));
        break;
    }
    case eQuestBringResources: {
        const type_resource_quest& resources = static_cast<const type_resource_quest&>(quest);
        for (i32 i = 0; i < NUM_RESOURCES; ++i) {
            if (resources.m_resources[i] > 0)
                goals.push_back(goalOf("resource.def", i, resources.m_resources[i], false, true));
        }
        break;
    }
    case eQuestBeASpecificHero:
        goals.push_back(portraitOf(static_cast<const type_be_hero_quest&>(quest).m_requiredHero));
        break;
    case eQuestBelongToASpecificPlayer:
        goals.push_back(goalOf("crest58.def", static_cast<const type_belong_to_player_quest&>(quest).m_requiredOwner,
                               0, true, false));
        break;
    default:
        break;
    }
    return goals;
}

// The hut or the guard on the map, by its number in the map's list.
i32 objectOf(TAdventureObjectType type, u32 number)
{
    const std::vector<CObject>& objects = gpGame->worldMap.Objects;
    for (size_t i = 0; i < objects.size(); ++i) {
        // Objects that went away, as a guard, keep their place in the list.
        if (objects[i].TypeID >= gpGame->worldMap.ObjectTypes.size() || objects[i].get_type() != type)
            continue;
        const type_point trigger = objects[i].get_trigger();
        if (trigger.x < 0)
            continue;
        const NewmapCell* const cell = gpGame->get_cell(trigger);
        if (cell->get_map_object() == type && cell->get_map_extraInfo() == number)
            return static_cast<i32>(i);
    }
    return -1;
}

std::string daysText(const TQuestEntry& entry)
{
    if (!entry.hasLimit)
        return language::Tr("quest.log.no_limit");
    if (entry.daysLeft < 0)
        return language::Tr("quest.log.over");
    if (entry.daysLeft == 0)
        return language::Tr("quest.log.last_day");
    if (entry.daysLeft == 1)
        return language::Tr("quest.log.one_day");
    return format_string(language::Tr("quest.log.days"), entry.daysLeft);
}

u16 daysColor(const TQuestEntry& entry)
{
    if (!entry.hasLimit)
        return ink();
    if (entry.daysLeft < 0)
        return shade(84, 52, 34);
    return entry.daysLeft <= LATE_DAYS ? shade(150, 24, 12) : ink();
}

std::unique_ptr<TQuestEntry> entryOf(i32 number)
{
    std::unique_ptr<TQuestEntry> entry(new TQuestEntry);
    const i32 huts = static_cast<i32>(gpGame->worldMap.SeerHutList.size());
    const bool isHut = number < huts;
    type_quest* quest;
    if (isHut) {
        const TSeerHut& hut = gpGame->worldMap.SeerHutList[number];
        quest = hut.get_quest();
        entry->sentence = hut.get_log_text();
        // Of those with many things the verb is bring, or learn for the skills.
        entry->brief = format_string(
            quest->get_type() == eQuestAchievePrimarySkillLevel ? language::Tr("quest.log.learn")
                                                               : language::Tr("quest.log.bring"),
            hut.GetName());
        entry->object = objectOf(SEER, number);
    } else {
        const type_quest_guard& guard = gpGame->worldMap.m_questGuardList[number - huts];
        quest = guard.get_quest();
        entry->sentence = guard.get_log_text();
        entry->brief = language::Tr("quest.log.gate");
        entry->object = objectOf(QUEST_GUARD, number - huts);
    }
    entry->goals = goalsOf(*quest);
    entry->hasLimit = quest->m_limit >= 0;
    entry->daysLeft = entry->hasLimit ? quest->m_limit - gpGame->get_current_turn() : 0;
    entry->quest = quest;
    if (entry->object >= 0) {
        const CObject& object = gpGame->worldMap.Objects[entry->object];
        const CSprite* const sprite = gpGame->worldMap.Sprites[object.TypeID];
        if (sprite)
            entry->place = TItemPicture::OfObject(*sprite, 0).Cropped().Within(66, 58);
    }
    return entry;
}

// A hero's way to a place, after a search from where they stand.
struct TTrip {
    i32 days = NO_ROUTE;
    i32 cost = 0;
};

// Counts the days as the hero spends them: a step that the rest of a day is too
// short for waits for the next morning. The map's pointer does not count that rest.
TTrip tripOf(hero& traveler, type_point target)
{
    TTrip trip;
    const type_point from = traveler.get_location();
    if (from == target) {
        trip.days = 0;
        return trip;
    }
    if (!gpSearchArray->get_cell(target, false)->visited)
        return trip;
    const i32 oldX = traveler.targetX, oldY = traveler.targetY, oldZ = traveler.targetZ;
    traveler.targetX = target.x;
    traveler.targetY = target.y;
    traveler.targetZ = target.z;
    const i32 steps = gpSearchArray->BuildPath(&traveler, PATH_UNLIMITED_MOBILITY);
    traveler.targetX = oldX;
    traveler.targetY = oldY;
    traveler.targetZ = oldZ;
    if (steps <= 0)
        return trip;
    const i32 wholeDay = traveler.GetMobility();
    i32 left = traveler.currMobility;
    i32 days = 0;
    i32 before = 0;
    // The last step comes first.
    for (i32 i = steps - 1; i >= 0; --i) {
        const i32 cost = gpSearchArray->get_step_cell(i)->cost;
        if (cost - before > left) {
            ++days;
            left = wholeDay;
        }
        left -= cost - before;
        before = cost;
    }
    gpSearchArray->clear_path();
    trip.days = days;
    trip.cost = before;
    return trip;
}

// Who could finish each quest now: whoever is there on the earliest day, of
// those the hero that the player has chosen, then the one with the shortest way.
// It is the search of a click on the map, which knows only what the player has
// explored and ends at boats, monsters and gates. So no route does not mean that
// a hero cannot get there.
void findHeroes(std::vector<std::unique_ptr<TQuestEntry>>& entries, i32 player)
{
    const playerData& owner = gpGame->player[player];
    // The search is for the player whose turn it is.
    const bool canSearch = gpCurPlayer == &owner && gpCurPlayer->IsLocalHuman();
    std::vector<TTrip> best(entries.size());
    std::vector<THeroID> finishers(entries.size(), eHeroNone);
    bool searched = false;
    for (i32 i = -1; i < owner.numHeroes; ++i) {
        // The chosen hero first, and not again in the list.
        const THeroID id = i < 0 ? owner.currHero : owner.heroes[i];
        if (id == eHeroNone || (i >= 0 && id == owner.currHero))
            continue;
        hero& other = *gpGame->GetHero(id);
        if (other.playerOwner != player)
            continue;
        bool isSeeded = false;
        for (size_t at = 0; at < entries.size(); ++at) {
            TQuestEntry& entry = *entries[at];
            if (entry.quest->deadline_expired() || !entry.quest->can_complete_quest(&other))
                continue;
            TTrip trip;
            if (canSearch && entry.object >= 0) {
                if (!isSeeded) {
                    const type_point nowhere(NO_MAP_COORDINATE, NO_MAP_COORDINATE, NO_MAP_COORDINATE);
                    gpSearchArray->SeedPosition(&other, other.get_location(), nowhere, PATH_UNLIMITED_MOBILITY,
                                                (other.flags & hero::HERO_FLAG_IN_BOAT) != 0,
                                                const_normal_search, other.currMobility, false);
                    isSeeded = searched = true;
                }
                trip = tripOf(other, gpGame->worldMap.Objects[entry.object].get_trigger());
            }
            const TTrip& old = best[at];
            const bool isFirst = finishers[at] == eHeroNone;
            const bool isSooner = trip.days != NO_ROUTE
                && (old.days == NO_ROUTE || trip.days < old.days
                    || (trip.days == old.days && trip.cost < old.cost && finishers[at] != owner.currHero));
            if (isFirst || isSooner) {
                finishers[at] = id;
                best[at] = trip;
            }
        }
    }
    // The map searches anew for the chosen hero.
    if (searched)
        gpAdvManager->Reseed(0, 0);
    for (size_t at = 0; at < entries.size(); ++at) {
        if (finishers[at] == eHeroNone)
            continue;
        entries[at]->ready = true;
        entries[at]->travelDays = best[at].days;
        entries[at]->hero = portraitOf(finishers[at]).picture.Within(33, 22);
    }
}

std::string travelText(const TQuestEntry& entry)
{
    if (entry.travelDays == NO_ROUTE)
        return "";
    if (entry.travelDays == 0)
        return language::Tr("quest.log.today");
    if (entry.travelDays == 1)
        return language::Tr("quest.log.trip_day");
    return format_string(language::Tr("quest.log.trip_days"), entry.travelDays);
}

// A piece of the parchment, drawn by the one that writes on it.
void drawParchment(const widget& place)
{
    Bitmap816* const picture = ResourceManager::GetBitmap816(PARCHMENT);
    if (!picture)
        return;
    picture->Draw(place.x, place.y, place.width, place.height, gpWindowManager->screenBitmap,
                  place.parentWindow->x + place.x, place.parentWindow->y + place.y, false);
    ResourceManager::Dispose(picture);
}

// A line between two rows.
class TRowLine : public border {
public:
    explicit TRowLine(i32 top) : border(ROW_LEFT + 1, top, ROW_WIDTH - 2, 1, NO_WIDGET_ID, 0) {}
    virtual void Draw() const
    {
        gpWindowManager->screenBitmap->FillRect(parentWindow->x + x, parentWindow->y + y, width, 1,
                                                shade(122, 84, 50));
    }
};

}

class TQuestRow : public button {
public:
    explicit TQuestRow(i32 row)
        : button(ROW_LEFT, ROW_TOP + row * ROW_STEP, ROW_WIDTH, ROW_HEIGHT,
                 TQuestPicturesWindow::FIRST_ROW_ID + row, "QLexit.def", 0, 0, false, 0),
          m_entry(NULL), m_isChosen(false)
    {
    }

    void Set(const TQuestEntry* entry, bool isChosen)
    {
        m_entry = entry;
        m_isChosen = isChosen;
        // Below the last quest there is nothing to click.
        send_message(entry ? WIDGET_SET_STATUS : WIDGET_CLEAR_STATUS, WIDGET_ACTIVE | WIDGET_DRAWN);
    }

    virtual void Draw() const
    {
        drawParchment(*this);
        if (!m_entry)
            return;
        Bitmap16Bit& canvas = *gpWindowManager->screenBitmap;
        const i32 left = parentWindow->x + x;
        const i32 top = parentWindow->y + y;
        const TQuestEntry& entry = *m_entry;
        entry.place.Draw(&canvas, left + PLACE_MIDDLE - entry.place.Width() / 2,
                         top + (ROW_HEIGHT - entry.place.Height()) / 2);
        if (!entry.hero.IsEmpty()) {
            const i32 heroX = left + 3;
            const i32 heroY = top + ROW_HEIGHT - 3 - entry.hero.Height();
            entry.hero.Draw(&canvas, heroX, heroY);
            canvas.FrameRect(heroX - 1, heroY - 1, entry.hero.Width() + 2, entry.hero.Height() + 2,
                             shade(92, 50, 28));
        }
        // More than two things need the room of the sentence, and a long sentence has
        // none: then the pictures say it.
        const i32 lines = smallFont->LineLength(entry.sentence.c_str(), TEXT_WIDTH);
        const bool isBrief = entry.goals.size() > 2 || lines > MOST_LINES
            || (lines == MOST_LINES && entry.hasLimit && !fitsBesideDays(TEXT_WIDTH));
        drawText(canvas, left + TEXT_LEFT, top, isBrief);
        drawGoals(canvas, left + GOALS_RIGHT, top, isBrief ? WIDE_GOALS_WIDTH : GOALS_WIDTH);
        if (m_isChosen)
            canvas.FrameRect(left, top, width, height, shade(255, 238, 170));
    }

private:
    enum { READY_GAP = 8, TRAVEL_GAP = 4 };

    std::string readyText() const
    {
        if (!m_entry->ready)
            return "";
        return m_entry->travelDays == NO_ROUTE ? language::Tr("quest.log.ready")
                                               : language::Tr("quest.log.ready_in");
    }

    // With the days until the hero is there.
    i32 readyWidth() const
    {
        const i32 travel = smallFont->get_string_width(travelText(*m_entry).c_str());
        return smallFont->get_string_width(readyText().c_str()) + (travel ? TRAVEL_GAP + travel : 0);
    }

    // The word goes behind the days that are left, or below them.
    bool fitsBesideDays(i32 room) const
    {
        return !m_entry->ready
            || smallFont->get_string_width(daysText(*m_entry).c_str()) + READY_GAP + readyWidth() <= room;
    }

    void drawText(Bitmap16Bit& canvas, i32 left, i32 top, bool isBrief) const
    {
        const std::string& text = isBrief ? m_entry->brief : m_entry->sentence;
        const i32 room = isBrief ? SHORT_TEXT_WIDTH : TEXT_WIDTH;
        const i32 step = lineHeight();
        const std::string days = daysText(*m_entry);
        const i32 daysWidth = smallFont->get_string_width(days.c_str());
        const i32 lines = std::min<i32>(smallFont->LineLength(text.c_str(), room), MOST_LINES);
        const bool isBeside = fitsBesideDays(room);
        // Where there is no line for both, that there is no limit is not said.
        const bool showsDays = isBeside || lines < MOST_LINES || m_entry->hasLimit;
        // Four lines fill the row: then those without a sentence move closer.
        const i32 after = showsDays + !isBeside;
        const i32 closer = (lines + after) * step > ROW_HEIGHT - 2 ? step - 2 : step;
        i32 y = top + (ROW_HEIGHT - lines * step - after * closer) / 2;
        write(canvas, text.c_str(), left, y, room, lines * step, ink(), font::LEFT_JUSTIFIED);
        y += lines * step;
        if (showsDays) {
            write(canvas, days.c_str(), left, y, daysWidth + 2, step, daysColor(*m_entry), font::LEFT_JUSTIFIED);
            if (isBeside)
                left += daysWidth + READY_GAP;
            else
                y += closer;
        }
        if (!m_entry->ready)
            return;
        const std::string ready = readyText();
        const std::string travel = travelText(*m_entry);
        const i32 wordWidth = smallFont->get_string_width(ready.c_str());
        const u16 green = shade(36, 92, 28);
        write(canvas, ready.c_str(), left, y, wordWidth + 2, step, green, font::LEFT_JUSTIFIED);
        // Red when the hero would come too late.
        const bool isLate = m_entry->hasLimit && m_entry->travelDays > m_entry->daysLeft;
        if (!travel.empty())
            write(canvas, travel.c_str(), left + wordWidth + TRAVEL_GAP, y,
                  smallFont->get_string_width(travel.c_str()) + 2, step,
                  isLate ? shade(150, 24, 12) : green, font::LEFT_JUSTIFIED);
    }

    void drawGoals(Bitmap16Bit& canvas, i32 right, i32 top, i32 room) const
    {
        const i32 count = static_cast<i32>(m_entry->goals.size());
        if (count <= 2) {
            const i32 GAP = 7;
            const i32 LARGEST = 48;
            const i32 size = count ? std::min(LARGEST, (room - GAP * (count - 1)) / count) : 0;
            i32 x = right;
            for (i32 i = count - 1; i >= 0; --i) {
                const TQuestGoal& goal = m_entry->goals[i];
                const TItemPicture& picture = goal.Fitted(size, size);
                x -= picture.Width();
                const i32 y = top + (ROW_HEIGHT - picture.Height()) / 2 - (goal.countBelow ? 6 : 0);
                drawGoal(canvas, goal, picture, x, y);
                if (goal.countBelow) {
                    const i32 textWidth = smallFont->get_string_width(goal.count.c_str()) + 2;
                    write(canvas, goal.count.c_str(), x + (picture.Width() - textWidth) / 2 + 1,
                          y + picture.Height() + 2, textWidth, lineHeight(), ink(), font::LEFT_JUSTIFIED);
                }
                x -= GAP;
            }
            return;
        }
        // In two rows, the second of which may have fewer:
        //
        //     [1] [2] [3] [4]
        //      [5]  [6]  [7]
        const i32 upper = (count + 1) / 2;
        for (i32 i = 0; i < count; ++i) {
            const bool isLower = i >= upper;
            const i32 inRow = isLower ? count - upper : upper;
            const i32 cell = std::min(38, room / inRow);
            const TQuestGoal& goal = m_entry->goals[i];
            const i32 CELL_HEIGHT = 27;
            const TItemPicture& picture = goal.Fitted(cell - 3, CELL_HEIGHT);
            const i32 cellX = right - cell * (inRow - (isLower ? i - upper : i));
            drawGoal(canvas, goal, picture, cellX + (cell - picture.Width()) / 2,
                     top + (isLower ? 33 : 2) + (CELL_HEIGHT - picture.Height()) / 2);
        }
    }

    void drawGoal(Bitmap16Bit& canvas, const TQuestGoal& goal, const TItemPicture& picture, i32 x, i32 y) const
    {
        picture.Draw(&canvas, x, y);
        if (goal.framed)
            canvas.FrameRect(x - 1, y - 1, picture.Width() + 2, picture.Height() + 2, shade(92, 50, 28));
        if (m_entry->ready) {
            const i32 left = parentWindow->x + this->x;
            const i32 top = parentWindow->y + this->y;
            const RECT row = { left, top, left + width, top + height };
            picture.DrawGlow(&canvas, x, y, row);
        }
        if (!goal.count.empty() && !(goal.countBelow && m_entry->goals.size() <= 2)) {
            const i32 textWidth = smallFont->get_string_width(goal.count.c_str()) + 2;
            smallFont->DrawBoundedString(goal.count.c_str(), &canvas, x + picture.Width() - textWidth + 1,
                                         y + picture.Height() - lineHeight() + 1, textWidth, lineHeight(),
                                         font::WHITE, font::RIGHT_JUSTIFIED);
        }
    }

    const TQuestEntry* m_entry;
    bool m_isChosen;
};

// The box at the bottom of the parchment, which the original leaves empty.
class TShowOnMapButton : public button {
public:
    TShowOnMapButton()
        : button(37, 476, 274, 20, TQuestPicturesWindow::SHOW_ID, "QLexit.def", 0, 0, false, KEYCODE_M),
          m_sign(0)
    {
    }

    virtual void Draw() const
    {
        drawParchment(*this);
        m_sign = signNow();
        if (status & WIDGET_DISABLED)
            return;
        Bitmap16Bit& canvas = *gpWindowManager->screenBitmap;
        const char* const text = language::Tr("quest.log.show");
        const i32 textWidth = smallFont->get_string_width(text) + 2;
        const i32 GAP = 5;
        const i32 sign = m_sign ? hint_line::SignWidth(platform::Button::Use) + GAP : 0;
        const i32 pressed = (status & WIDGET_SELECTED) != 0;
        i32 left = parentWindow->x + x + (width - sign - textWidth) / 2 + pressed;
        const i32 top = parentWindow->y + y + pressed;
        if (m_sign)
            left = hint_line::DrawSign(platform::Button::Use, &canvas, left,
                                       top + (height - hint_line::SIGN_HEIGHT) / 2) + GAP;
        write(canvas, text, left, top, textWidth, height - pressed, ink(), font::VERT_CENTER_JUSTIFIED);
    }

    // The player took the gamepad, or put it away.
    bool IsOutdated() const { return m_sign != signNow(); }

private:
    // 0 for none, and another number for each look.
    static u32 signNow()
    {
        return hint_line::Wanted()
            ? hint_line::SignLook(platform::Button::Use, hint_line::TAPPED) + 1
            : 0;
    }

    mutable u32 m_sign;
};

TQuestPicturesWindow::TQuestPicturesWindow(const std::vector<i32>& quests, i32 player, bool canShow)
    : CAdvPopup(205, 32, 389, 535, SAVEBACK), m_show(new TShowOnMapButton), m_first(0), m_chosen(0),
      m_toShow(-1)
{
    SetShape(PARCHMENT);
    for (i32 number : quests)
        m_entries.push_back(entryOf(number));

    findHeroes(m_entries, player);

    Widgets.push_back(new bitmapBorder(0, 0, width, height, NO_WIDGET_ID, PARCHMENT, widget::BITMAP_BORDER));
    for (i32 i = 0; i < ROWS; ++i) {
        if (i && i < Count())
            Widgets.push_back(new TRowLine(ROW_TOP + i * ROW_STEP - 3));
        m_rows.push_back(new TQuestRow(i));
        Widgets.push_back(m_rows.back());
    }
    Widgets.push_back(new slider(335, 112, SLIDER_FRAME_SIZE, 343, SLIDER_ID,
                                 std::max(1, Count() - (ROWS - 1)), scrolled, slider::BROWN, ROWS));
    Widgets.push_back(m_show);
    button* const close = new button(324, 470, 32, 32, DIALOG_RETURN_OK, "QLexit.def",
                                     button::eButtonNormal, button::eButtonSelected, true, KEYCODE_ENTER);
    LetEscapeClose(close);
    Widgets.push_back(close);
    for (widget* added : Widgets)
        AddWidget(added, APPEND_PRIORITY);
    m_show->enable(canShow && Count() > 0);
    setRows();
}

TQuestPicturesWindow::~TQuestPicturesWindow()
{
    for (widget* added : Widgets)
        delete added;
}

const TQuestEntry* TQuestPicturesWindow::EntryAt(i32 row) const
{
    const i32 quest = m_first + row;
    return quest >= 0 && quest < Count() ? m_entries[quest].get() : NULL;
}

std::string TQuestPicturesWindow::ChosenText() const
{
    return m_entries.empty() ? std::string() : m_entries[m_chosen]->sentence;
}

void TQuestPicturesWindow::setRows()
{
    for (i32 i = 0; i < ROWS; ++i)
        m_rows[i]->Set(EntryAt(i), m_first + i == m_chosen);
}

void TQuestPicturesWindow::scrolled(i32 state, heroWindow* window)
{
    TQuestPicturesWindow& log = *static_cast<TQuestPicturesWindow*>(window);
    log.m_first = state;
    // The button below shows the chosen one, which must not be out of view.
    log.m_chosen = std::clamp(log.m_chosen, state, state + ROWS - 1);
    log.setRows();
    log.DrawWindow(true);
}

// Also brings it into view.
void TQuestPicturesWindow::choose(i32 quest)
{
    if (quest < 0 || quest >= Count() || quest == m_chosen)
        return;
    m_chosen = quest;
    m_first = std::clamp(m_first, m_chosen - (ROWS - 1), m_chosen);
    GetWidget(SLIDER_ID)->send_message(widget::WIDGET_SET_SLIDER_STATE, m_first);
    setRows();
    DrawWindow(true);
}

i32 TQuestPicturesWindow::WindowHandler(message& msg)
{
    if (m_show->IsOutdated()) {
        m_show->Draw();
        gpWindowManager->UpdateScreen(x + m_show->x, y + m_show->y, m_show->width, m_show->height);
    }
    const i32 result = CAdvPopup::WindowHandler(msg);
    if (result)
        return result;
    if (msg.id == MESSAGE_KEY_DOWN && (msg.codeX == KEYCODE_UP || msg.codeX == KEYCODE_DOWN)) {
        choose(m_chosen + (msg.codeX == KEYCODE_UP ? -1 : 1));
        return MESSAGE_DISPATCH_CONSUME;
    }
    if (msg.id == MESSAGE_WIDGET) {
        const i32 row = msg.codeY - FIRST_ROW_ID;
        const bool onRow = row >= 0 && row < ROWS && EntryAt(row);
        if (msg.codeX == widget::WIDGET_RIGHT_SELECT && onRow) {
            const TQuestEntry& entry = *EntryAt(row);
            NormalDialog((entry.sentence + "\n\n" + daysText(entry)).c_str(), NORMAL_DIALOG_POPUP);
            return MESSAGE_DISPATCH_CONSUME;
        }
        if (msg.codeX == widget::WIDGET_DESELECT && onRow) {
            choose(m_first + row);
            return MESSAGE_DISPATCH_CONSUME;
        }
        if (msg.codeX == widget::WIDGET_DESELECT && msg.codeY == SHOW_ID) {
            m_toShow = m_entries[m_chosen]->object;
            return ExitDialog(msg);
        }
    }
    return TrueFalseDialogHandler(msg);
}

namespace quest_mark {

namespace {

const i32 FADE_IN = 200;  // milliseconds
const i32 SHINES = 2600;
const i32 FADE_OUT = 600;

struct TMark {
    i32 object = -1;
    u32 began = 0;
    type_point place;
    i32 left = 0;  // on the map, in pixels
    i32 top = 0;
    TItemPicture picture;
};
TMark g_mark;

}

void Begin(i32 number)
{
    g_mark = TMark();
    const NewfullMap& map = gpGame->worldMap;
    if (number < 0 || number >= static_cast<i32>(map.Objects.size()))
        return;
    const CObject& object = map.Objects[number];
    const CObjectType& type = map.ObjectTypes[object.TypeID];
    const CSprite* const sprite = map.Sprites[object.TypeID];
    if (!sprite)
        return;
    g_mark.object = number;
    g_mark.began = GameTime::Get();
    g_mark.place = type_point(object.x, object.y, object.z);
    g_mark.left = (object.x - type.Width + 1) * ADV_TILE_SIZE;
    g_mark.top = (object.y - type.Height + 1) * ADV_TILE_SIZE;
    g_mark.picture = TItemPicture::OfObject(*sprite, 0);
}

void Draw()
{
    if (g_mark.object < 0 || gbDrawingPuzzle)
        return;
    const i32 elapsed = GameTime::ElapsedSince(g_mark.began);
    if (elapsed >= SHINES || elapsed < 0) {
        g_mark = TMark();
        return;
    }
    if (gpAdvManager->map_origin.z != g_mark.place.z)
        return;
    const i32 strength = elapsed < FADE_IN ? 256 * elapsed / FADE_IN
        : elapsed > SHINES - FADE_OUT     ? 256 * (SHINES - elapsed) / FADE_OUT
                                          : 256;
    const RECT view = { mapViewLeft(), ADVENTURE_VIEW_TOP, mapViewRight(), ADVENTURE_VIEW_BOTTOM };
    g_mark.picture.DrawGlow(gpWindowManager->screenBitmap,
                            g_mark.left - gpAdvManager->map_origin.x * ADV_TILE_SIZE
                                + gpAdvManager->scrollX + mapViewOrigin(),
                            g_mark.top - gpAdvManager->map_origin.y * ADV_TILE_SIZE
                                + gpAdvManager->scrollY + ADVENTURE_VIEW_TOP,
                            view, strength);
}

}
