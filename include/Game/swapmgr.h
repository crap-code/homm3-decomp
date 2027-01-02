#ifndef HOMM3_SWAPMGR_H
#define HOMM3_SWAPMGR_H

#include "fixed_ints.h"
#include "basemgr.h"
#include "hero.h"
#include "window.h"
#include "exchange.h"
#include "exchangepanel.h"

class Bitmap816;
class bitmapBorder;
class button;
class CNetMsg;
class CNetMsgHandler;
class CSwapManagerChatEdit;
struct message;

class TSwapWindow : public heroWindow {
public:
    textWidget* m_chatText;
    CSwapManagerChatEdit* m_chatEdit;

    // The trade arrow points from the giver to the receiver.
    bitmapBorder* m_leftArrow;
    bitmapBorder* m_rightArrow;
    button* m_receiveButton;
    i32 m_field60;  // The last four bytes are unused. Their type is unknown.

    TSwapWindow(hero* heroes[]);
    virtual ~TSwapWindow();
    void UpdateArrows();

    // The buttons that give and swap are there. In a network game the chat has
    // their place.
    bool HasPanel() const { return m_hasPanel; }
    // Puts the signs of the gamepad's buttons on one group, or on none for
    // GROUP_COUNT.
    void ShowSigns(exchange::EGroup group);

private:
    bool m_hasPanel;
    exchange::EGroup m_signs;
};

enum ESwapSelectSide {
    kSwapSelectLeft = 0,
    kSwapSelectRight = 1,
};

// HandleMonster waits for a source stack, then a destination.
enum ESwapArmySelection {
    kSwapArmyAwaitingSource = -1,
    kSwapArmySourceSelected = 0,
};

// Equipment slots have a second icon underneath the clickable one.
// UpdateSlot uses both layers to highlight a legal drop target.
enum ESwapWidgetId {
    kSwapLeftExperience = 0x51,
    kSwapRightExperience,
    kSwapLeftSpellPoints,
    kSwapRightSpellPoints,
    kSwapLeftQuestLog = 0x55,
    kSwapRightQuestLog = 0x56,
    kSwapLeftHeroName,
    kSwapRightHeroName,
    kSwapLeftBackpackLeft = 0x63,
    kSwapRightBackpackLeft = 0x64,
    kSwapLeftBackpackRight = 0x65,
    kSwapRightBackpackRight = 0x66,
    kSwapSplitLeft = 0x67,
    kSwapSplitRight = 0x68,
    kSwapStatusBar = 0x7a,
    kSwapStatusText = 0x7b,
    kSwapLeftArtifactUnderlay0 = 0x96,
    kSwapRightArtifactUnderlay0 = kSwapLeftArtifactUnderlay0 + kNumArtifactSlots,
    kSwapChatEdit = 0x12c,
    kSwapChatText,
    kSwapReceiveFromAlly = 0x12e,
    // Each group of buttons in turn (exchangepanel.h).
    kSwapPanelFirst = 0x136,
    kSwapPanelLast = kSwapPanelFirst + exchange::GROUP_COUNT * exchange::ACTION_COUNT - 1,
    kSwapTradeRequestDone = 0x7800,
};

// The four primary skill icons sit between the two columns of values.
// Both columns of army icons also have a separate row of troop counts.
enum ESwapRolloverWidgetId {
    kSwapRolloverHeroLeft = 1,
    kSwapRolloverHeroRight,
    kSwapRolloverLeftPrimary0,
    kSwapRolloverLeftPrimary1,
    kSwapRolloverLeftPrimary2,
    kSwapRolloverLeftPrimary3,
    kSwapRolloverRightPrimary0 = 8,
    kSwapRolloverRightPrimary1,
    kSwapRolloverRightPrimary2,
    kSwapRolloverRightPrimary3,
    kSwapRolloverLeftArmy0 = 13,
    kSwapRolloverLeftArmy1,
    kSwapRolloverLeftArmy2,
    kSwapRolloverLeftArmy3,
    kSwapRolloverLeftArmy4,
    kSwapRolloverLeftArmy5,
    kSwapRolloverLeftArmy6,
    kSwapRolloverRightArmy0,
    kSwapRolloverRightArmy1,
    kSwapRolloverRightArmy2,
    kSwapRolloverRightArmy3,
    kSwapRolloverRightArmy4,
    kSwapRolloverRightArmy5,
    kSwapRolloverRightArmy6,
    kSwapRolloverLeftArtifact0,
    kSwapRolloverLeftArtifact1,
    kSwapRolloverLeftArtifact2,
    kSwapRolloverLeftArtifact3,
    kSwapRolloverLeftArtifact4,
    kSwapRolloverLeftArtifact5,
    kSwapRolloverLeftArtifact6,
    kSwapRolloverLeftArtifact7,
    kSwapRolloverLeftArtifact8,
    kSwapRolloverLeftArtifact9,
    kSwapRolloverLeftArtifact10,
    kSwapRolloverLeftArtifact11,
    kSwapRolloverLeftArtifact12,
    kSwapRolloverLeftArtifact13,
    kSwapRolloverLeftArtifact14,
    kSwapRolloverLeftArtifact15,
    kSwapRolloverLeftArtifact16,
    kSwapRolloverLeftArtifact17,
    kSwapRolloverLeftArtifact18,
    kSwapRolloverRightArtifact0,
    kSwapRolloverRightArtifact1,
    kSwapRolloverRightArtifact2,
    kSwapRolloverRightArtifact3,
    kSwapRolloverRightArtifact4,
    kSwapRolloverRightArtifact5,
    kSwapRolloverRightArtifact6,
    kSwapRolloverRightArtifact7,
    kSwapRolloverRightArtifact8,
    kSwapRolloverRightArtifact9,
    kSwapRolloverRightArtifact10,
    kSwapRolloverRightArtifact11,
    kSwapRolloverRightArtifact12,
    kSwapRolloverRightArtifact13,
    kSwapRolloverRightArtifact14,
    kSwapRolloverRightArtifact15,
    kSwapRolloverRightArtifact16,
    kSwapRolloverRightArtifact17,
    kSwapRolloverRightArtifact18,
    kSwapRolloverLeftArmyCount0 = 65,
    kSwapRolloverLeftArmyCount1,
    kSwapRolloverLeftArmyCount2,
    kSwapRolloverLeftArmyCount3,
    kSwapRolloverLeftArmyCount4,
    kSwapRolloverLeftArmyCount5,
    kSwapRolloverLeftArmyCount6,
    kSwapRolloverRightArmyCount0,
    kSwapRolloverRightArmyCount1,
    kSwapRolloverRightArmyCount2,
    kSwapRolloverRightArmyCount3,
    kSwapRolloverRightArmyCount4,
    kSwapRolloverRightArmyCount5,
    kSwapRolloverRightArmyCount6,
    kSwapRolloverLeftBackpack0 = 89,
    kSwapRolloverLeftBackpack1,
    kSwapRolloverLeftBackpack2,
    kSwapRolloverLeftBackpack3,
    kSwapRolloverLeftBackpack4,
    kSwapRolloverRightBackpack0,
    kSwapRolloverRightBackpack1,
    kSwapRolloverRightBackpack2,
    kSwapRolloverRightBackpack3,
    kSwapRolloverRightBackpack4,
    kSwapRolloverSpecialtyLeft = 105,
    kSwapRolloverSpecialtyRight,
    kSwapRolloverMoraleLeft,
    kSwapRolloverMoraleRight,
    kSwapRolloverLuckLeft,
    kSwapRolloverLuckRight,
    kSwapRolloverExperienceLeft,
    kSwapRolloverExperienceRight,
    kSwapRolloverSpellPointsLeft,
    kSwapRolloverSpellPointsRight,
    kSwapRolloverPrimaryIcon0,
    kSwapRolloverPrimaryIcon1,
    kSwapRolloverPrimaryIcon2,
    kSwapRolloverPrimaryIcon3,
    kSwapRolloverLeftSkill0 = 200,
    kSwapRolloverLeftSkill1,
    kSwapRolloverLeftSkill2,
    kSwapRolloverLeftSkill3,
    kSwapRolloverLeftSkill4,
    kSwapRolloverLeftSkill5,
    kSwapRolloverLeftSkill6,
    kSwapRolloverLeftSkill7,
    kSwapRolloverRightSkill0,
    kSwapRolloverRightSkill1,
    kSwapRolloverRightSkill2,
    kSwapRolloverRightSkill3,
    kSwapRolloverRightSkill4,
    kSwapRolloverRightSkill5,
    kSwapRolloverRightSkill6,
    kSwapRolloverRightSkill7,
};

// The eighth scenario of the Armageddon's Blade campaign.
enum EArmageddonsBladeCampaignGuard {
    ARMAGEDDONS_BLADE_MAP = 7
};

class swapManager final : public baseManager {
public:
    TSwapWindow* m_parent;
    Bitmap816* m_border;
    hero* m_heroes[2];

    // Reset clears all four indices to -1.
    i32 m_sourceHeroIndex;
    i32 m_destinationHeroIndex;
    i32 m_sourceArmySlot;
    i32 m_destinationArmySlot;
    // -1 for no selection, 0 for an army slot. In Heroes II the same field
    // held the kind of the selected item, and 1 meant an artifact.
    i32 m_armySelectionPending;

    // In a network trade between two humans, the giver sends updates.
    // The left hero gives first. Requesting items reverses the roles.
    bool m_humanPlayerTrade;
    bool m_givingToAlly;

    // Restore the previous handler when the trade window closes.
    CNetMsgHandler* m_previousNetMsgHandler;
    CNetMsgHandler* m_netMsgHandler;

    swapManager(hero* leftHero, hero* rightHero);
    void Reset();
    virtual i32 Open(i32 newPriority);
    virtual void Close();
    virtual i32 Main(message& msg);
    i32 DrawSwapWin();
    bool IsLeftHero();
    bool IsRightHero();
    hero* GetOtherHero();
    hero* GetOurHero();
    void DrawSelector();
    void SendHeroUpdate();
    i32 ExitSwapManager(message& msg);
    void OnChatUpdate();
private:
    void SendTradeRequestDone();
    void update_artifact_widget(i32 id, TArtifact artifact);
    void UpdateSlot(i32 iHero, TArtifactSlot slot);
    void update_all_slots();
    void UpdateBackpackItem(i32 iHero, i32 i);
    void UpdateBackpack(i32 iHero);
    void HandleMonster(i32 iHero, i32 iMonster, i32 bRightMouse, bool bShift);
    void handle_artifact_click(i32 side, i32 id, bool right_click);
    void handle_backpack_click(i32 side, i32 id, bool right_click);

public:
    void SwapMons();
    void ViewMon();
private:
    void SetRolloverText(i32 codeY);

    // --- The buttons that give and swap ---
    // What the mouse or the focus is on, by its widget. The gamepad's buttons
    // and the keys act on that.
    i32 m_pointedAt;
    exchange::EGroup m_group;

    // What goes to the other hero.
    struct TChoice {
        enum EKind { NOTHING, STACK, WORN, IN_BACKPACK, IN_HAND };
        EKind kind;
        i32 side;
        i32 slot;
    };
    // The stack that was clicked, or the artifact that the pointer carries.
    TChoice Chosen(exchange::EGroup group) const;
    TChoice PointedAt() const;
    void PointTo(i32 id);
    void ShowSigns();
    void HandleExchangeKey(i32 key);
    void HandlePanelClick(i32 id);
    void Give(exchange::EGroup group, i32 side, const TChoice& choice);
    void GiveAll(exchange::EGroup group, i32 side, const TChoice& kept);
    void SwapAll(exchange::EGroup group);
    void ShowExchange();
    void OfferAssembly(i32 side, const exchange::TSlots& filled);
    void SayNoRoom(i32 side, TArtifact artifact);
    void SetPanelText(i32 id, utf8::Text& text) const;
public:
    void Update();
    void HandleHeroUpdateMsg(CNetMsg* pNetMsg);
    void OnWidgetDeselect(message& msg, i32& exitFlag);
    void OnReceiveFromAlly();
    void OnGiveMeStuffMsg();
    bool CanModHero(i32 hero);
    // Of an ally's hero the buttons take nothing.
    bool CanTakeFrom(i32 side);
};

#endif
