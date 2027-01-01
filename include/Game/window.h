#ifndef HOMM3_WINDOW_H
#define HOMM3_WINDOW_H

#include "Platform/Utf8.h"
#include <vector>

#include "fixed_ints.h"
#include "layers.h"
#include "screen.h"

class widget;
class textWidget;
struct message;
class Bitmap16Bit;

// AddWidget, AddWindow and AddManager choose the next priority after
// the tail of the list, starting at zero for an empty list.
const i32 APPEND_PRIORITY = -1;

// SetWinText uses these IDs to select a section of jktext.txt.
enum EWindowTextId {
    WIN_TEXT_HERO = 6,
    WIN_TEXT_OVERVIEW = 9,
    WIN_TEXT_SHIPYARD = 12,
    WIN_TEXT_THIEVES_GUILD = 14,
    WIN_TEXT_TAVERN = 22,
    WIN_TEXT_GATE = 24,
    WIN_TEXT_BLACKSMITH = 25
};

// Each setup row assigns a text resource to a widget in one window.
struct SWinSetup {
    u8 m_windowId;
    u16 m_widgetId;
    utf8::View m_text;
};

// SetHelpText assigns both messages to the same widget.
struct THelpText {
    utf8::View Rollover;
    utf8::View RightClick;
};

// A window links its widgets in drawing order and can save the part
// of the screen it covers.
class heroWindow {
public:
    // DROP_SHADOW extends the saved background by eight pixels to the
    // right and below the window, and with soft shadows to all sides.
    enum TAttribute {
        NORMAL = 0,
        BACKDROP = 1,
        SAVEBACK = 2,
        DIALOG = 4,
        NOSAVEBACK = 8,
        DROP_SHADOW = 0x10,
        // On a wide display: the window has the margins beside the game's
        // screen. Every other full-screen window stands between leather.
        WIDE_MAP = 0x10000,
        // A message or a question. The screen behind it stays as it is.
        MESSAGE_BOX = 0x20000
    };
    enum TStatus {
        NO_STATUS = 0,
        VISIBLE = 1,
        CORRUPT = 2
    };

    // An inclusive range for drawing or messaging every widget.
    enum {
        MIN_WIDGET_ID = -0xffff,
        MAX_WIDGET_ID = 0xffff
    };
    heroWindow(i32 winX, i32 winY, i32 winWidth, i32 winHeight, u32 winType);
    void MoveWindow(i32 deltaX, i32 deltaY);
    void CenterWindow(i32 centerX = DIALOG_CENTER, i32 centerY = DIALOG_CENTER);
    i32 BroadcastMessage(message& msg);
    i32 BroadcastMessage(i32 id, i32 codeX, i32 codeY, intptr_t extra);
    i32 BroadcastMessage(i32 id, i32 codeX, i32 codeY, utf8::View text);
    i32 WidgetSetText(i32 id, utf8::View text);
    i32 WidgetSetStatus(i32 id, i32 status);
    i32 WidgetClearStatus(i32 id, i32 status);
    widget* findWidgetPtr(i32 mx, i32 my) const;
    i32 findWidget(i32 mx, i32 my) const;
    void AddWidget(widget* newWidget, i32 newPriority);
    void RemoveWidget(widget* killWidget);
    void ExpungeWidgets();
    void RemoveAndDeleteWidget(i32 inID);
    void EnableAllWidgets(bool enable);
    widget* GetWidget(i32 id);
    void SetFocus(i32 id);
    i32 GetFocus();
    void ReplaceBackground();

protected:
    static i32 HeroWindowHandler(message& msg);

private:
    enum { DropShadowXOffset = 8, DropShadowYOffset = 8 };
    // How far the shadow reaches: to the left and above, to the right and below.
    // The soft one is 5 pixels wide to the left and above, and 29 to the right
    // and below. A window keeps the shadow it was made with.
    const bool m_softShadow;
    i32 SpaceBefore() const { return type & DROP_SHADOW && m_softShadow ? 5 : 0; }
    i32 SpaceAfter() const { return type & DROP_SHADOW ? (m_softShadow ? 29 : 8) : 0; }
    void MarkLayer() const;
    void DrawBackground() const;
    void GrabBackground();
    void DarkenShadow() const;
    void DarkenSoftShadow() const;
    i32 SaveBackground();
    void RestoreBackground(bool update);

public:
    // Shows the window with its shadow.
    void UpdateWindow() const;
    // Whether the screen behind it goes dark with soft shadows.
    bool HasBackdrop() const;
    // Some windows are no rectangle: the quest log is a torn piece of parchment.
    // Where one is missing in its rectangle, the screen behind it shows:
    //
    //     map map map map
    //     map/~~~~~~~\map     the corners are the map's, with its light
    //     map|  log  |map     and its backdrop
    bool HasShape() const { return !m_behind.empty(); }
    // A point of the rectangle, from its corner.
    bool ShowsBehind(i32 column, i32 row) const { return HasShape() && m_behind[row * width + column]; }
    void Sleep(bool sleep);
    // The window manager skips sleeping windows.
    bool IsAsleep() const { return m_sleepCount > 0; }
    // Whether the screen may take another width under this open window
    // (heroWindowManager::FitScreen).
    virtual bool LetsScreenFit() const { return false; }
    // The leather beside the window was drawn again.
    virtual void MarginsChanged() {}
    bool IsFullScreen() const { return width >= SCREEN_WIDTH && height >= SCREEN_HEIGHT; }

    virtual ~heroWindow();
    virtual i32 Open(i32 newPriority, bool update);
    virtual void Close(bool update);
    virtual i32 handle_message(message& msg);
    virtual void handle_widget_hover(widget* current);
    // With no ID range the window draws every widget.
    virtual void DrawWindow(bool update, i32 iLowID = MIN_WIDGET_ID,
                            i32 iHighID = MAX_WIDGET_ID);
    virtual void DoModal(bool fadeIn);
    // Bring the area of these widgets from memory to the screen.
    void ShowWidgets(i32 lowId, i32 highId) const;
    void DrawReference();

protected:
    // The window has the outline of its background picture, which is as large. No
    // widget may stand where that is clear.
    void SetShape(const char* picture);
    void delete_widgets();
    virtual void AddWidgetsToMessageStream();

    virtual void OnSleep(bool goToSleep);

public:
    i32 priority;
    heroWindow* nextWindow;
    heroWindow* prevWindow;
    u32 type;
    TStatus status;
    i32 x;
    i32 y;
    i32 width;
    i32 height;
    widget* headWidget;
    widget* tailWidget;
    typedef std::vector<widget*> TWidgetVector;
    TWidgetVector Widgets;

protected:
    i32 focusId;

private:
    Bitmap16Bit* background;
    layers::TKept m_keptLayer;
    // For each pixel of the rectangle whether the screen behind shows there. Empty
    // for a window that fills its rectangle.
    std::vector<u8> m_behind;

public:
    i32 m_sleepCount;
};

// Tracks the last widget under the pointer for rollover and help messages.
class CHeroWindowEx : public heroWindow {
public:
    CHeroWindowEx(i32 winX, i32 winY, i32 winWidth, i32 winHeight, u32 winType);

    virtual i32 handle_message(message& msg)
    {
        return WindowHandler(msg);
    }
    virtual i32 WindowHandler(message& msg);
    virtual bool ProcessHover(i32 mouseX, i32 mouseY);
    virtual bool ProcessRightSelect(i32 id);
    void SetHelpText(THelpText* pHelpText, i32 start, i32 stop, bool copyText);

protected:
    i32 m_lastIMHoverID;

    virtual i32 OnWidgetDeselect(i32 id, bool& bExitFlag);
    virtual textWidget* GetRolloverWidget();
};

bool InitializeWinSetupText();
void SetWinText(heroWindow* win, i32 winId);

#endif
