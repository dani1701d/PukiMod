#include "cbase.h"
#include "html_mainmenu.h"
#include <vgui/ISurface.h>
#include <vgui/KeyCode.h>
#include "cdll_int.h"
#include "filesystem.h"
#include "igamesystem.h"
#include "ienginevgui.h"
#include <vgui/IVGui.h>
#include <vgui_controls/Panel.h>

#include "tier0/memdbgon.h"

extern IVEngineClient* engine;

CHTMLMainMenu* g_pHTMLMainMenu = nullptr;
static float s_flOpenTime = 0.0f;   // когда меню создали
static float s_flCloseTime = 0.0f;   // когда меню закрыли
static bool  s_bStockUIRequested = false;   // открыли штатное окно (настройки и т.п.)
static bool  s_bStockUISeen = false;   // GameUI реально показался
static float s_flStockUITime = 0.0f;
static bool s_bMenuOnClientLayer = false;
static char s_szPendingCmd[256] = "";

void CCustomHTML::OnKeyCodeTyped(vgui::KeyCode code)
{
    if (code == KEY_ESCAPE && engine->IsInGame())
    {
        if (Plat_FloatTime() - s_flOpenTime > 0.3f)
            CHTMLMainMenu::CloseMenu();
        return;
    }
    BaseClass::OnKeyCodeTyped(code);
}

void CCustomHTML::OnFinishRequest(const char* url, const char* pageTitle,
    const CUtlMap<CUtlString, CUtlString>& headers)
{
    BaseClass::OnFinishRequest(url, pageTitle, headers);
    CHTMLMainMenu::PushGameState();   // страница загрузилась - отдаём ей состояние
}

// Строки попадают внутрь JS-литерала, поэтому вычищаем всё опасное
static void SanitizeForJS(const char* in, char* out, int outSize)
{
    int j = 0;
    for (; *in && j < outSize - 1; ++in)
    {
        unsigned char c = (unsigned char)*in;
        out[j++] = (c == '"' || c == '\'' || c == '\\' || c == '<' || c < 32) ? '_' : (char)c;
    }
    out[j] = '\0';
}

void CHTMLMainMenu::PushGameState()
{
    if (!g_pHTMLMainMenu)
        return;

    const bool bInGame = engine->IsInGame();
    char map[128] = "", name[128] = "";
    int maxPlayers = 0;

    if (bInGame)
    {
        SanitizeForJS(engine->GetLevelName(), map, sizeof(map));
        maxPlayers = engine->GetMaxClients();

        player_info_t pi;
        if (engine->GetPlayerInfo(engine->GetLocalPlayer(), &pi))
            SanitizeForJS(pi.name, name, sizeof(name));
    }

    char js[512];
    Q_snprintf(js, sizeof(js),
        "window.gameState={inGame:%s,map:\"%s\",maxPlayers:%d,playerName:\"%s\"};"
        "if(window.onGameState)window.onGameState(window.gameState);",
        bInGame ? "true" : "false", map, maxPlayers, name);

    g_pHTMLMainMenu->m_pHTMLPanel->RunJavascript(js);
}

CHTMLMainMenu::CHTMLMainMenu(vgui::Panel* parent, const char* name)
    : BaseClass(parent, name, false)
{
    int w, h;
    engine->GetScreenSize(w, h);

    SetBounds(0, 0, w, h);
    SetTitleBarVisible(false);
    SetCloseButtonVisible(false);
    SetMinimizeButtonVisible(false);
    SetMaximizeButtonVisible(false);
    SetMenuButtonVisible(false);
    SetSizeable(false);
    SetMoveable(false);

    m_pHTMLPanel = new CCustomHTML(this, "HTMLMainMenuPanel");
    m_pHTMLPanel->SetBounds(0, 0, w, h);

    char absolutePath[MAX_PATH];
    if (g_pFullFileSystem && g_pFullFileSystem->GetLocalPath("html/menu.html", absolutePath, sizeof(absolutePath)))
    {
        V_FixSlashes(absolutePath, '/');   // для file:/// надёжнее прямые слэши
        char url[MAX_PATH + 32];
        Q_snprintf(url, sizeof(url), "file:///%s", absolutePath);
        m_pHTMLPanel->OpenURL(url, "");
    }

    SetVisible(true);
    SetKeyBoardInputEnabled(true);
    SetMouseInputEnabled(true);

    s_flOpenTime = Plat_FloatTime();
}

CHTMLMainMenu::~CHTMLMainMenu()
{
    // Обнуляем, только если глобал всё ещё указывает на НАС.
    // Иначе затрём указатель на уже созданное новое меню.
    if (g_pHTMLMainMenu == this)
        g_pHTMLMainMenu = nullptr;
}

void CHTMLMainMenu::PerformLayout()
{
    BaseClass::PerformLayout();

    int w, h;
    GetSize(w, h);
    m_pHTMLPanel->SetBounds(0, 0, w, h);
}

void CHTMLMainMenu::OpenMenu(bool bMainMenu)
{
    if (g_pHTMLMainMenu)
        return;

    const bool bClientLayer = !bMainMenu && engine->IsInGame();
    s_bMenuOnClientLayer = bClientLayer;
    vgui::VPANEL parent = enginevgui->GetPanel(bClientLayer ? PANEL_CLIENTDLL : PANEL_GAMEUIDLL);

    CHTMLMainMenu* pMenu = new CHTMLMainMenu(NULL, "HTMLMainMenu");
    if (parent)
        pMenu->SetParent(parent);

    g_pHTMLMainMenu = pMenu;
}

void CHTMLMainMenu::RunAction(const char* cmd)
{
    if (!cmd || !cmd[0])
        return;

    // Штатные окна GameUI: сначала активируем GameUI, команду отправим из Update
    if (engine->IsInGame() && Q_strnicmp(cmd, "gamemenucommand", 15) == 0)
    {
        Msg("[HTMLMenu] stock command queued: %s\n", cmd);

        CloseMenu();
        s_bStockUIRequested = true;
        s_bStockUISeen = false;
        s_flStockUITime = Plat_FloatTime();
        Q_strncpy(s_szPendingCmd, cmd, sizeof(s_szPendingCmd));
        engine->ClientCmd_Unrestricted("gameui_activate");
        return;
    }

    engine->ClientCmd_Unrestricted(cmd);
}

void CHTMLMainMenu::CloseMenu()
{
    if (!g_pHTMLMainMenu)
        return;

    Msg("[HTMLMenu] closed\n");

    CHTMLMainMenu* pMenu = g_pHTMLMainMenu;
    g_pHTMLMainMenu = nullptr;
    s_flCloseTime = Plat_FloatTime();

    pMenu->SetVisible(false);
    pMenu->SetMouseInputEnabled(false);
    pMenu->SetKeyBoardInputEnabled(false);
    pMenu->MarkForDeletion();
}

void CHTMLMainMenu::ToggleMenu()
{
    if (g_pHTMLMainMenu) CloseMenu();
    else OpenMenu();
}

void CHTMLMainMenu::OnKeyCodePressed(vgui::KeyCode code)
{
    // В главном меню (без карты) ESC не должен оставлять пустой экран
    if (code == KEY_ESCAPE && engine->IsInGame())
    {
        CloseMenu();
        return;
    }
    BaseClass::OnKeyCodePressed(code);
}

void CHTMLMainMenu::OnCommand(const char* command)
{
    if (Q_stricmp(command, "Close") == 0)
        CloseMenu();
    else
        BaseClass::OnCommand(command);
}

//-----------------------------------------------------------------------------
// Жизненный цикл меню
//-----------------------------------------------------------------------------
class CHTMLMenuWatcher : public vgui::Panel
{
    DECLARE_CLASS_SIMPLE(CHTMLMenuWatcher, vgui::Panel);
public:
    CHTMLMenuWatcher() : BaseClass(NULL, "HTMLMenuWatcher"), m_flDisconnected(0.0f)
    {
        SetVisible(false);
        vgui::ivgui()->AddTickSignal(GetVPanel(), 100);
    }

    void Stop() { vgui::ivgui()->RemoveTickSignal(GetVPanel()); }

    virtual void OnTick() override
    {
        // Подключаемся/играем - ничего не делаем
        if (engine->IsConnected())
        {
            m_flDisconnected = 0.0f;
            return;
        }

        const float now = Plat_FloatTime();
        if (m_flDisconnected == 0.0f)
            m_flDisconnected = now;

        // Меню нет, либо оно осталось на клиентской панели от игры
        const bool bNeedMenu = !g_pHTMLMainMenu || s_bMenuOnClientLayer;

        if (bNeedMenu && now - m_flDisconnected > 0.4f)
        {
            Msg("[HTMLMenu] disconnected, recreating menu on GameUI layer\n");
            CHTMLMainMenu::CloseMenu();
            CHTMLMainMenu::OpenMenu(true);
        }
    }

private:
    float m_flDisconnected;
};

class CHTMLMenuSystem : public CAutoGameSystemPerFrame
{
public:
    CHTMLMenuSystem() : CAutoGameSystemPerFrame("CHTMLMenuSystem"),
        m_bArmed(false), m_bWaitingHide(false), m_nStockFrames(0), m_flNextPush(0), m_pWatcher(nullptr) {
    }

    virtual void PostInit() override
    {
        CHTMLMainMenu::OpenMenu(true);
        m_pWatcher = new CHTMLMenuWatcher();
    }

    virtual void Shutdown() override
    {
        if (m_pWatcher)
        {
            m_pWatcher->Stop();
            m_pWatcher->MarkForDeletion();
            m_pWatcher = nullptr;
        }
        CHTMLMainMenu::CloseMenu();
    }

    virtual void LevelInitPreEntity() override
    {
        CHTMLMainMenu::CloseMenu();
        m_bArmed = m_bWaitingHide = false;
        m_nStockFrames = 0;
        s_bStockUIRequested = s_bStockUISeen = false;
        s_szPendingCmd[0] = '\0';
    }

    virtual void LevelShutdownPostEntity() override
    {
        m_bArmed = m_bWaitingHide = false;
        m_nStockFrames = 0;
        s_bStockUIRequested = s_bStockUISeen = false;
        s_szPendingCmd[0] = '\0';

        // Только закрываем. Новое меню создаст CHTMLMenuWatcher чуть позже
        CHTMLMainMenu::CloseMenu();
    }

    virtual void Update(float frametime) override
    {
        if (g_pHTMLMainMenu && Plat_FloatTime() > m_flNextPush)
        {
            m_flNextPush = Plat_FloatTime() + 0.5f;
            CHTMLMainMenu::PushGameState();
        }

        if (!engine->IsInGame() || !enginevgui)
            return;

        const bool bStockVisible = enginevgui->IsGameUIVisible();
        const bool bConsole = engine->Con_IsVisible();

        // Ждём, пока загрузочный экран уйдёт и игра реально пойдёт
        if (!m_bArmed)
        {
            if (!bStockVisible)
                m_bArmed = true;
            return;
        }

        if (s_bStockUIRequested)
        {
            const float now = Plat_FloatTime();

            if (bStockVisible)
            {
                if (!s_bStockUISeen)
                {
                    s_bStockUISeen = true;
                    s_flStockUITime = now;
                }
                else if (s_szPendingCmd[0] && now - s_flStockUITime > 0.15f)
                {
                    Msg("[HTMLMenu] running stock command: %s\n", s_szPendingCmd);
                    engine->ClientCmd_Unrestricted(s_szPendingCmd);
                    s_szPendingCmd[0] = '\0';
                }
            }
            else if (s_bStockUISeen || now - s_flStockUITime > 1.0f)
            {
                // GameUI закрыли (или он не открылся) - возвращаем HTML-меню
                s_bStockUIRequested = s_bStockUISeen = false;
                s_szPendingCmd[0] = '\0';
                CHTMLMainMenu::OpenMenu();
            }
            return;
        }

        // Мы уже отправили gameui_hide, ждём его выполнения
        if (m_bWaitingHide)
        {
            if (!bStockVisible)
                m_bWaitingHide = false;
            m_nStockFrames = 0;
            return;
        }

        // Стандартное меню видно, а консоль нет - это Esc.
        // Требуем 2 кадра подряд, чтобы не поймать момент,
        // когда консоль уже открылась, а Con_IsVisible() ещё не обновился.
        if (bStockVisible && !bConsole)
            m_nStockFrames++;
        else
            m_nStockFrames = 0;

        if (m_nStockFrames < 2)
            return;

        m_nStockFrames = 0;

        if (g_pHTMLMainMenu)
        {
            CHTMLMainMenu::CloseMenu();
        }
        else if (Plat_FloatTime() - s_flCloseTime > 0.3f)
        {
            CHTMLMainMenu::OpenMenu();
        }

        engine->ClientCmd_Unrestricted("gameui_hide");
        m_bWaitingHide = true;
    }

private:
    bool m_bArmed;        // загрузка завершена, можно реагировать на Esc
    bool m_bWaitingHide;  // ждём, пока стандартное меню реально скроется
    int m_nStockFrames;
    float m_flNextPush;
    CHTMLMenuWatcher* m_pWatcher;
};
static CHTMLMenuSystem s_HTMLMenuSystem;

CON_COMMAND(toggle_html_menu, "Opens or closes the HTML main menu")
{
    CHTMLMainMenu::ToggleMenu();
}