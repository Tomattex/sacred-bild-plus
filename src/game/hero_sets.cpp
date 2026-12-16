#include "game/hero_sets.h"
#include "config.h"
#include "game/ui_canvas.h"
#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/mouse.h"
#include "sacred/ui.h"
#include "sig.h"

#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

namespace
{
    using namespace Sacred;

    constexpr int kSets = 9;
    constexpr uint16_t kFont = 1;                   // the menu entries' typeface, smaller (as the lobby selector's)
    constexpr int kRow = 24, kArrow = 22;
    constexpr int kTop = 128;                       // under the network screen's title (the campaign's has none)
    constexpr uint32_t kGold = 0xFFE6C45A, kGoldLit = 0xFFFFEAA8, kDim = 0xFFB8B0A0;
    constexpr uint32_t kShadow = 0xC0000000;        // under it: the waterfall behind is bright
    constexpr uint16_t kLoadLocal = 5;              // refresh: empty the slots, load the heroes saved on this PC

    // cUI_Character (ENG 0070C6A0, thiscall (what)): lays the slots out again.
    uintptr_t g_refreshAddress = 0;
    const Sig::Entry kSigs[] = {
        {"characterRefresh", "66 8B 44 24 04 56 66 85 C0 8B F1 74 ?? 66 3D 01 00 75 ?? 57 81 C6 B4 01 00 00 BF 08 00 00 00",
            0, Sig::Take::Match, &g_refreshAddress},
    };
    Thiscall<uint32_t(cUI_Character* self, uint32_t what)> g_refresh{};

    std::atomic<int> g_set{1};
    std::atomic<int> g_switchTo{0};     // the set an arrow picked; draw (the screen's thread) switches

    struct Hit
    {
        int step;
        float left, top, right, bottom;     // canvas coordinates
    };
    SRWLOCK g_hitsLock = SRWLOCK_INIT;
    Hit g_hits[2];
    int g_hitCount = 0;
    bool g_swallowUp = false;

    // While a set other than 1 is chosen: "Save\HeroNN.pax" (any case, maybe after ".\") as that set's file.
    bool setFile(const char* path, char (&out)[MAX_PATH])
    {
        const int set = g_set.load(std::memory_order_relaxed);
        if (set <= 1 || !path)
        {
            return false;
        }
        const char* p = path[0] == '.' && (path[1] == '\\' || path[1] == '/') ? path + 2 : path;
        if (_strnicmp(p, "save", 4) != 0 || (p[4] != '\\' && p[4] != '/') || _strnicmp(p + 5, "hero", 4) != 0)
        {
            return false;
        }
        const char* digits = p + 9;
        if (!std::isdigit(static_cast<unsigned char>(digits[0])) || !std::isdigit(static_cast<unsigned char>(digits[1])) ||
            _stricmp(digits + 2, ".pax") != 0)
        {
            return false;
        }
        std::snprintf(out, sizeof(out), "Save\\Sets\\%d\\Hero%c%c.pax", set, digits[0], digits[1]);
        return true;
    }

    const char* in(const char* path, char (&buffer)[MAX_PATH])
    {
        return setFile(path, buffer) ? buffer : path;
    }

    decltype(&CreateFileA) g_createFile = nullptr;
    decltype(&CopyFileA) g_copyFile = nullptr;
    decltype(&DeleteFileA) g_deleteFile = nullptr;
    decltype(&GetFileAttributesA) g_getAttributes = nullptr;
    decltype(&SetFileAttributesA) g_setAttributes = nullptr;

    HANDLE WINAPI hookCreateFile(LPCSTR name, DWORD access, DWORD share, LPSECURITY_ATTRIBUTES security, DWORD disposition,
        DWORD flags, HANDLE templ)
    {
        char buffer[MAX_PATH];
        return g_createFile(in(name, buffer), access, share, security, disposition, flags, templ);
    }

    BOOL WINAPI hookCopyFile(LPCSTR from, LPCSTR to, BOOL failIfExists)
    {
        char a[MAX_PATH], b[MAX_PATH];
        return g_copyFile(in(from, a), in(to, b), failIfExists);
    }

    BOOL WINAPI hookDeleteFile(LPCSTR name)
    {
        char buffer[MAX_PATH];
        return g_deleteFile(in(name, buffer));
    }

    DWORD WINAPI hookGetAttributes(LPCSTR name)
    {
        char buffer[MAX_PATH];
        return g_getAttributes(in(name, buffer));
    }

    BOOL WINAPI hookSetAttributes(LPCSTR name, DWORD attributes)
    {
        char buffer[MAX_PATH];
        return g_setAttributes(in(name, buffer), attributes);
    }

    template <class Fn>
    bool hookImport(const char* name, Fn& original, Fn replacement, bool quiet)
    {
        original = reinterpret_cast<Fn>(Patch::iat("KERNEL32.dll", name, reinterpret_cast<void*>(replacement), quiet));
        return original != nullptr;
    }

    std::string folder(int set)
    {
        return "Save\\Sets\\" + std::to_string(set);
    }

    // A hero file of the chosen set is there (the game's loader reads SAVE\HERO00.PAX .. HERO07.PAX).
    bool anyHero()
    {
        for (int i = 0; i < cUI_Character::slotCount; ++i)
        {
            char name[MAX_PATH], buffer[MAX_PATH];
            std::snprintf(name, sizeof(name), "Save\\Hero%02d.pax", i);
            if (GetFileAttributesA(in(name, buffer)) != INVALID_FILE_ATTRIBUTES)
            {
                return true;
            }
        }
        return false;
    }

    void choose(int set)
    {
        if (set > 1)
        {
            CreateDirectoryA("Save\\Sets", nullptr);
            CreateDirectoryA(folder(set).c_str(), nullptr);
        }
        g_set = set;
        WritePrivateProfileStringW(L"Game", L"HeroSet", std::to_wstring(set).c_str(), ConfigFile::path().c_str());
        LOG("Hero sets: set {} ({})", set, set > 1 ? folder(set) : std::string("Save"));
    }

    // The character screen showing the heroes saved on this PC: the campaign's or the network menu's (switchable),
    // or the character export in game (not); nullptr while none shows or a message box is up. The campaign's shows
    // them on Import, and its class choice shows the set too: Import is enabled only while the set has heroes.
    cUI_Character* screen(cUI_Manager* manager, bool& switchable)
    {
        if (!manager)
        {
            return nullptr;
        }
        const auto* dialog = reinterpret_cast<const cUI_Control2*>(manager->dialog);
        if (dialog && dialog->visible())
        {
            return nullptr;
        }
        if ((manager->flags & cUI_Manager::inMenus) && (manager->flags & cUI_Manager::menusCreated))
        {
            constexpr int kCampaign = 1, kNetwork = 4;
            switchable = true;
            auto* campaign = static_cast<cUI_Character*>(manager->menus[kCampaign]);
            if (campaign && campaign->visible())
            {
                const auto mode = campaign->mode;
                return mode == cUI_Character::creation || mode == cUI_Character::classPicked ||
                    mode == cUI_Character::localChoice ? campaign : nullptr;
            }
            const auto* network = static_cast<const cUI_Network*>(manager->menus[kNetwork]);
            cUI_Character* character = network && network->visible() && network->screen == cUI_Network::character
                ? network->characterScreen : nullptr;
            return character && character->mode == cUI_Character::networkPicked &&
                (character->localHeroes[0] || character->localHeroes[1]) ? character : nullptr;
        }
        switchable = false;
        return UiState::exclusive() == UiState::Window::character
            ? static_cast<cUI_Character*>(UiState::exclusiveWindow()) : nullptr;
    }

    void drawText(cFont* font, IDirect3DDevice7* device, int x, int y, int16_t width, const wchar_t* text, uint32_t color)
    {
        font->draw(device, UiRect{x + 1, y + 1, width, kRow}, text, kShadow, 0);
        font->draw(device, UiRect{x, y, width, kRow}, text, color, 0);
    }

    void setHits(const Hit* hits, int count)
    {
        AcquireSRWLockExclusive(&g_hitsLock);
        for (int i = 0; i < count; ++i)
        {
            g_hits[i] = hits[i];
        }
        g_hitCount = count;
        ReleaseSRWLockExclusive(&g_hitsLock);
    }
}

void HeroSets::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Hero sets: the character screen's refresh was not found, no hero sets");
        return;
    }
    g_refresh.address = g_refreshAddress;
    // CreateFileA last: once a set's files are opened there, the other names must follow.
    const bool hooked = hookImport("CopyFileA", g_copyFile, &hookCopyFile, true) &
        hookImport("DeleteFileA", g_deleteFile, &hookDeleteFile, true) &
        hookImport("GetFileAttributesA", g_getAttributes, &hookGetAttributes, true) &
        hookImport("SetFileAttributesA", g_setAttributes, &hookSetAttributes, true) &
        hookImport("CreateFileA", g_createFile, &hookCreateFile, false);
    if (!g_createFile)
    {
        g_refresh.address = 0;
        LOG("Hero sets: the game's CreateFileA import was not found, no hero sets");
        return;
    }
    const int set = static_cast<int>(GetPrivateProfileIntW(L"Game", L"HeroSet", 1, ConfigFile::path().c_str()));
    if (set > 1 && set <= kSets)
    {
        CreateDirectoryA("Save\\Sets", nullptr);
        CreateDirectoryA(folder(set).c_str(), nullptr);
        g_set = set;
    }
    LOG("Hero sets: set {}{}", g_set.load(), hooked ? "" : " (some of the game's file imports were not found)");
}

void HeroSets::draw(cUI_Manager* manager, IDirect3DDevice7* device)
{
    bool switchable = false;
    cUI_Character* character = g_refresh ? screen(manager, switchable) : nullptr;
    cFontManager* fonts = cFontManager::instance();
    cFont* font = fonts && fonts->fonts.size() > kFont ? fonts->fonts[kFont] : nullptr;
    if (!character || !font || !device)
    {
        g_switchTo = 0;
        setHits(nullptr, 0);
        return;
    }
    if (const int to = g_switchTo.exchange(0); to && switchable)
    {
        choose(to);
        if (character->mode == cUI_Character::creation || character->mode == cUI_Character::classPicked)
        {
            // Import, as the class choice sets it (setMode ENG 0070CD50: enabled while the set has a hero). Not
            // with the game's loader: it empties the slots of the missing heroes, which hold the classes here.
            if (character->newCharacter)
            {
                if (anyHero())
                {
                    character->newCharacter->setFlags(cUI_Control2::enabledFlag);
                }
                else
                {
                    character->newCharacter->clearFlags(cUI_Control2::enabledFlag);
                }
            }
        }
        else
        {
            // The pedestals of the new set; the pick of the old one goes, as when its hero is deleted.
            character->selectedSlot = -1;
            for (cUI_Control2* button : {character->next, character->erase})
            {
                if (button)
                {
                    button->clearFlags(cUI_Control2::enabledFlag);
                }
            }
            g_refresh(character, kLoadLocal);
        }
    }

    // < Hero set N >, centered under the title.
    const UiCanvas::Frame frame = UiCanvas::frame();
    const cMouse* mouse = cMouse::instance();
    const float mx = mouse ? mouse->x - frame.x : -1.0f, my = mouse ? mouse->y - frame.y : -1.0f;
    const std::wstring label = L"Hero set " + std::to_wstring(g_set.load());
    const int width = font->textWidth(label.c_str());
    const int left = 512 - width / 2, top = kTop;
    drawText(font, device, left, top, 200, label.c_str(), switchable ? kGold : kDim);
    if (!switchable)
    {
        setHits(nullptr, 0);
        return;
    }
    Hit hits[2];
    const int x[2] = {left - kArrow - 6, left + width + 6};
    for (int i = 0; i < 2; ++i)
    {
        hits[i] = {i ? 1 : -1, static_cast<float>(x[i]) + frame.x, static_cast<float>(top) + frame.y,
            static_cast<float>(x[i] + kArrow) + frame.x, static_cast<float>(top + kRow) + frame.y};
        const bool over = mx >= x[i] && mx < x[i] + kArrow && my >= top && my < top + kRow;
        drawText(font, device, x[i] + 6, top, kArrow, i ? L">" : L"<", over ? kGoldLit : kGold);
    }
    setHits(hits, 2);
}

bool HeroSets::message(UINT message, WPARAM)
{
    if (message == WM_LBUTTONUP)
    {
        return std::exchange(g_swallowUp, false);
    }
    if (message != WM_LBUTTONDOWN && message != WM_LBUTTONDBLCLK)
    {
        return false;
    }
    const cMouse* mouse = cMouse::instance();
    if (!mouse)
    {
        return false;
    }
    const float mx = static_cast<float>(mouse->x), my = static_cast<float>(mouse->y);
    int step = 0;
    AcquireSRWLockShared(&g_hitsLock);
    for (int i = 0; i < g_hitCount; ++i)
    {
        const Hit& h = g_hits[i];
        if (mx >= h.left && mx < h.right && my >= h.top && my < h.bottom)
        {
            step = h.step;
        }
    }
    ReleaseSRWLockShared(&g_hitsLock);
    if (!step)
    {
        return false;
    }
    const int current = g_switchTo.load() ? g_switchTo.load() : g_set.load();
    g_switchTo = (current - 1 + step + kSets) % kSets + 1;
    g_swallowUp = true;
    return true;
}
