#ifndef TZW_MAINMENU_H
#define TZW_MAINMENU_H
#include "2D/GUIWindowMgr.h"
#include "2D/GUITitledFrame.h"
#include "GameNodeEditor.h"
#include "UI/NodeGraphCanvas.h"

#include "Event/Event.h"
#include "Engine/EngineDef.h"

#include "2D/Sprite.h"

#include "2D/LabelNew.h"
#include "Utility/file/Data.h"
#include "OptionPanel.h"
#include <map>
namespace tzw
{
class GamePart;
class PainterUI;
class VehicleBroswer;
class NewWorldSettingUI;
class LoadWorldUI;
class InventoryUI;
class EditorPanel;
enum class WindowType
{
    INVENTORY,
    NODE_EDITOR,
    VEHICLE_FILE_BROWSER,
    RESUME_MENU,
    HELP_PAGE,
    ATTRIBUTE_WINDOW,
    PAINTER,
    MainMenu,
    OPTION_MENU,
    QUICK_DEBUG,
    WORLD_SETTING,
    PLAYER_INFO,
    ABOUT,
    Console,
    NEW_WORLD_SETTING,
    LOAD_WORLD,
};
class GameUISystem : public Singleton<GameUISystem>, public EventListener
{
public:
    GameUISystem();
    void init();
    void show();
    void hide();
    void toggle();
    void onFrameUpdate(float delta) override;

    bool isVisible() const;
    void setVisible(bool val);
    void initInGame();
    void openNodeEditor(GamePart* part);
    void setIsShowNodeEditor(bool isShow);
    void setIsShowAssetEditor(bool isShow);
    void popFloatTips(std::string floatString);
    void closeAllOpenedWindow();
    bool isNeedShowWindow();
    bool isAnyShow();
    bool hasTextFocus() const
    {
        return (GUIWindowMgr::shared()->focusedText() != nullptr);
    }
    void setIsFileBroswerOpen(bool isOpen);
    bool isOpenAssetEditor() const;
    void closeCurrentWindow();
    void setWindowShow(WindowType type, bool isShow);
    bool getWindowIsShow(WindowType type) const;
    void openInspectWindow(GamePart* part);
    void setPainterShow(bool isShow);

    void openMainMenu();
    void refreshCursorAndCrosshair();
    void setIsNeedShowCrossHair(bool isNeedShow);

private:
    bool m_isVisible = false;
    bool m_preAnyShow = false;
    void buildEntryMenu();
    void windowFields(WindowType type, GUIWindow& fields);
    GUIWindow* dialogFor(WindowType page);
    std::map<WindowType,GUIWindow*> m_dialogs;
    GUIWindow* m_entry = nullptr;
    GUIWindow* m_toolbar = nullptr;
    GUIWindow* m_dialog = nullptr;
    GUIWindow* m_loading = nullptr;
    LabelNew* m_loadingStatus = nullptr;
    GUIWindow* m_keyPrompt = nullptr;
    GUIWindow* m_avatar = nullptr;
    NodeGraphCanvas m_graphCanvas;
    std::vector<WindowType> m_windows;
    std::string m_command;
    float m_liveElapsed = 0;
    bool m_isNeedShowCrossHair = true;
    VehicleBroswer* m_fileBrowser = nullptr;
    NewWorldSettingUI* m_NewWorldSettingUI = nullptr;
    LoadWorldUI* m_loadWorldUI = nullptr;
    PainterUI* m_painterUI = nullptr;
    InventoryUI* m_inventoryUI = nullptr;
    EditorPanel* m_editorPanel = nullptr;
    Sprite* m_crossHair = nullptr;
    LabelNew* m_crossHairTipsInfo = nullptr;
    GamePart* m_curInspectPart = nullptr;
    Data m_helperData;
    OptionPanel m_option;

    GamePart* m_currControlPart = nullptr;

public:
    LabelNew* getCrossHairTipsInfo() const;
};

} // namespace tzw

#endif // TZW_MAINMENU_H
