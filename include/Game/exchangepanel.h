#ifndef HOMM3_EXCHANGEPANEL_H
#define HOMM3_EXCHANGEPANEL_H

#include "Platform/Utf8.h"
#include <vector>

#include "border.h"
#include "fixed_ints.h"
#include "optionparts.h"
#include "Platform/Gamepad.h"

class Bitmap16Bit;
class widget;

// The buttons between two heroes, where the original's picture has four arrows
// (swapmgr.h, exchange.h):
//
//          Army
//     [  <  ][  >  ]
//     [    <==>    ]
//
//        Artifacts
//     [  <  ][  >  ]
//     [    <==>    ]
//
// The last one swaps. Their leather comes from the original's pictures, as that
// of the option windows does.
namespace exchange {

enum EGroup { ARMY, ARTIFACTS, GROUP_COUNT };
enum EAction { TO_LEFT, TO_RIGHT, SWAP, ACTION_COUNT };

// Where they are in the window.
enum { PANEL_X = 328, PANEL_Y = 190, PANEL_WIDTH = 144, PANEL_HEIGHT = 282 };

// The bare leather in place of the arrows, from the same picture beside them.
class TBarePatch : public border {
public:
    explicit TBarePatch(utf8::View image);
    virtual ~TBarePatch();
    virtual void Draw() const;

private:
    TBarePatch(const TBarePatch&);
    TBarePatch& operator=(const TBarePatch&);
    Bitmap16Bit* m_leather;
};

// An arrow, and the sign of the gamepad's button while that acts here.
class TExchangeButton : public TOptionButton {
public:
    TExchangeButton(EGroup group, EAction action, i32 id);
    virtual void Draw() const;
    void ShowSign(bool shown) { m_hasSign = shown; }

private:
    EAction m_action;
    bool m_hasSign;
};

// The buttons that can do something, with their headings. From one hero nothing
// can be taken if that one is an ally's.
void AddPanel(std::vector<widget*>& widgets, i32 firstID, bool canTakeLeft, bool canTakeRight);

}

#endif
