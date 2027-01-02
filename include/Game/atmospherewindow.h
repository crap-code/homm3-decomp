#ifndef HOMM3_ATMOSPHEREWINDOW_H
#define HOMM3_ATMOSPHEREWINDOW_H

#include "Platform/Utf8.h"
#include "fixed_ints.h"
#include "optionwindow.h"

// How strong each part of the atmosphere is, Off, 1, 2 or 3, in which places
// there is any, and how spells look (atmosphere.h). No level is lit where
// the settings have another strength. More Options opens it.
class TAtmosphereWindow : public TOptionWindow {
public:
    TAtmosphereWindow();
    virtual bool LetsScreenFit() const { return true; }

    // Ten for each group.
    enum EWidgetIDs { PLACE_FIRST_ID = 390, GROUP_FIRST_ID = 400, GROUP_IDS = 10 };

protected:
    virtual void showAll();
    virtual bool choose(i32 id);
    virtual utf8::View helpOf(i32 id) const;
    virtual bool isSilent(i32 id) const;
};

#endif
