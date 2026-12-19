#include "game/potion_counts.h"
#include "config/ui.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sacred/text.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <vector>

namespace
{
    using namespace Sacred;

    // The players' records (ENG 00AD4448, 0x1180 bytes each; the taskbar's `player` picks one) hold the backpack's grid:
    // its columns (u16 +0x115C) and rows (u16 +0x115E), and a cell of 0x0C bytes per square from +0x18 whose first
    // dword is the item's id. The taskbar's potions (ENG 006E3C30) draw button i full where getPotionRef (005DA8C0)
    // finds an item of potion kind i + 1 in it, grey where not; an item's kind comes from its type (0043F760, thiscall
    // on the items table *00AAB5E4).
    constexpr uintptr_t kPlayerSize = 0x1180, kColumns = 0x115C, kRows = 0x115E, kCells = 0x18, kCellSize = 0x0C;
    constexpr uint16_t kPlayers = 32;

    constexpr uint16_t kFont = 7;                   // the game's small font, as the effects bar's times
    constexpr uint32_t kTextColor = 0xFFF0E6C8;
    constexpr uint32_t kOutline = 0xE0000000;

    uintptr_t g_potionsCall = 0, g_potions = 0, g_players = 0, g_items = 0;
    Sacred::Thiscall<uint32_t(void* items, uint32_t type)> g_potionKind{};
    // The game options' "potion buttons" (SHOWPOTIONS): thiscall on the options object.
    uintptr_t g_options = 0;
    Sacred::Thiscall<uint8_t(void* options)> g_showPotions{};

    constexpr const char* kTaskbarRender = "57 8B CE E8 ?? ?? ?? ?? 57 8B CE E8 ?? ?? ?? ?? 57 8B CE E8 ?? ?? ?? ?? 57 8B CE";
    constexpr const char* kPotionKind = "8B 46 10 8B 0D ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 8B 4C 24 2C 3B C1";
    constexpr const char* kPotionsRender = "55 56 8B F1 B9 ?? ?? ?? ?? E8 ?? ?? ?? ?? 84 C0 0F 84 BE 00 00 00";
    const Sig::Entry kSigs[] = {
        // In the taskbar's render (ENG 006E3D95): `push edi; mov ecx, esi; call ...` three times, the third its potions.
        {"taskbarPotionsCall", kTaskbarRender, 19, Sig::Take::Match, &g_potionsCall},
        {"taskbarPotions", kTaskbarRender, 20, Sig::Take::Rel32, &g_potions},
        {"potionActionBars", "A1 ?? ?? ?? ?? 85 C0 75 ?? 56 68 08 30 02 00 E8", 1, Sig::Take::Abs32, &g_players},
        // getPotionRef's `mov eax, [esi+10h]; mov ecx, [items]; push eax; call kindOf`
        {"potionItems", kPotionKind, 5, Sig::Take::Abs32, &g_items},
        {"potionKind", kPotionKind, 11, Sig::Take::Rel32, &g_potionKind},
        {"potionOptions", kPotionsRender, 5, Sig::Take::Abs32, &g_options},
        {"showPotions", kPotionsRender, 10, Sig::Take::Rel32, &g_showPotions},
    };

    template <class T>
    T at(uintptr_t base, uintptr_t offset)
    {
        T value;
        std::memcpy(&value, reinterpret_cast<const void*>(base + offset), sizeof(value));
        return value;
    }

    // The backpack's potions by kind (1..5), each item once. Read under SEH: the game's thread changes the backpack
    // while the UI draws.
    bool countPotions(const cUI_Taskbar2* taskbar, int (&counts)[cUI_Taskbar2::slotCount])
    {
        static std::vector<uint32_t> seen;
        seen.clear();
        __try
        {
            cObjectManager* objects = cObjectManager::instance();
            const uintptr_t players = *reinterpret_cast<const uintptr_t*>(g_players);
            void* items = *reinterpret_cast<void* const*>(g_items);
            if (!objects || !players || !items || taskbar->player >= kPlayers)
            {
                return false;
            }
            const uintptr_t player = players + taskbar->player * kPlayerSize;
            const uint32_t cells = static_cast<uint32_t>(at<uint16_t>(player, kColumns)) * at<uint16_t>(player, kRows);
            for (uint32_t i = 0; i < cells; ++i)
            {
                const uint32_t id = at<uint32_t>(player, kCells + i * kCellSize);
                cObject* item = id ? objects->object(id) : nullptr;
                if (!item || std::find(seen.begin(), seen.end(), id) != seen.end())
                {
                    continue;
                }
                const uint32_t kind = g_potionKind(items, item->type);
                if (kind >= 1 && kind <= cUI_Taskbar2::slotCount)
                {
                    seen.push_back(id);
                    ++counts[kind - 1];
                }
            }
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }

    void draw(cUI_Taskbar2* taskbar, IDirect3DDevice7* device)
    {
        cFontManager* fonts = cFontManager::instance();
        int counts[cUI_Taskbar2::slotCount] = {};
        if (!fonts || fonts->fonts.size() <= kFont || !fonts->fonts[kFont] || !countPotions(taskbar, counts))
        {
            return;
        }
        cFont* font = fonts->fonts[kFont];
        const int lineHeight = font->lineHeight(L'0');
        for (int i = 0; i < cUI_Taskbar2::slotCount; ++i)
        {
            if (counts[i] <= 0)
            {
                continue;
            }
            wchar_t text[8];
            std::swprintf(text, std::size(text), L"%d", counts[i]);
            const UiRect r = taskbar->potionButtons[i].absoluteRect();
            // At the button's bottom right, as a stack's count.
            const int x = r.x + r.width - font->textWidth(text) - 1, y = r.y + r.height - lineHeight + 1;
            for (int dy = -1; dy <= 1; ++dy)
            {
                for (int dx = -1; dx <= 1; ++dx)
                {
                    if (dx || dy)
                    {
                        font->draw(device, UiRect{x + dx, y + dy, 64, 32}, text, kOutline, 0);
                    }
                }
            }
            font->draw(device, UiRect{x, y, 64, 32}, text, kTextColor, 0);
        }
    }

    // The taskbar's potion buttons (thiscall (taskbar, device)): the counts go over them.
    void __fastcall potions(cUI_Taskbar2* taskbar, void* edx, IDirect3DDevice7* device)
    {
        reinterpret_cast<void(__fastcall*)(cUI_Taskbar2*, void*, IDirect3DDevice7*)>(g_potions)(taskbar, edx, device);
        if (Config::ui.potionCounts && device && g_showPotions(reinterpret_cast<void*>(g_options)))
        {
            draw(taskbar, device);
        }
    }
}

void PotionCounts::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::redirectCall(g_potionsCall, reinterpret_cast<const void*>(&potions)))
    {
        LOG("Potion counts: the taskbar's potion buttons were not found, no counts over them");
    }
}
