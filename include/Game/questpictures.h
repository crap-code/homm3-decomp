#ifndef HOMM3_QUESTPICTURES_H
#define HOMM3_QUESTPICTURES_H

#include "Platform/Utf8.h"
#include <memory>
#include <string>
#include <vector>

#include "advmgr_popup.h"
#include "fixed_ints.h"

class TQuestRow;
class TShowOnMapButton;
struct TQuestEntry;

// The quest log with pictures ("Quest Log Pictures" in More Options), on the
// parchment of the original's:
//
//     +--------------------------------------+
//     | (hut)   Bring 20 Wood and    (wood)  |^|
//     | [hero]  20 Ore to Kendrick   (ore )  |#|   five quests at a time
//     |         3 days left           20 20  | |
//     |         Ready: 2 days                | |
//     |--------------------------------------| |
//     | ...                                  |v|
//     +--------------------------------------+
//     |          Show on the Map           | (v)
//
// A hero who could finish the quest at the hut now has the portrait, and what is
// asked for shines then. Of several it is the one who is there first, and the
// days of that way stand behind the word. It says nothing that the seer has not told: of a
// monster to defeat there is only the picture, never the place.
class TQuestPicturesWindow : public CAdvPopup {
public:
    enum {
        ROWS = 5,
        FIRST_ROW_ID = 1,
        SLIDER_ID = 17,
        SHOW_ID = 18
    };

    // The quests as TQuestLogWindow::m_questLogList has them.
    TQuestPicturesWindow(const std::vector<i32>& quests, i32 player, bool canShow);
    virtual ~TQuestPicturesWindow();
    virtual i32 WindowHandler(message& msg);

    // For the focus: the rows are a list that takes the arrow keys.
    i32 First() const { return m_first; }
    i32 Chosen() const { return m_chosen; }
    i32 Count() const { return static_cast<i32>(m_entries.size()); }
    // The quest in a row, NULL below the last one.
    const TQuestEntry* EntryAt(i32 row) const;

    // The map object whose place the player asked for as the window closed, or -1.
    i32 ObjectToShow() const { return m_toShow; }
    // The sentence of the chosen quest.
    utf8::Text ChosenText() const;

private:
    static void scrolled(i32 state, heroWindow* window);
    void choose(i32 quest);
    void setRows();

    std::vector<std::unique_ptr<TQuestEntry>> m_entries;
    std::vector<TQuestRow*> m_rows;
    TShowOnMapButton* m_show;
    i32 m_first;
    i32 m_chosen;
    i32 m_toShow;
};

// The light around a hut or a guard on the map, for a moment after the log has
// shown where it is. It only lies over the map's picture.
namespace quest_mark {

void Begin(i32 object);
// After each drawing of the map.
void Draw();

}

#endif
