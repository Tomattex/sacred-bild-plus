#include "game/art_page.h"

#include "config/ui.h"
#include "game/ui_draw.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>
#include <cstring>
#include <string>

struct IDirect3DDevice7;

namespace
{
    using namespace Sacred;

    template <class T>
    T at(const void* base, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
        return value;
    }

    // The page's draw (ENG 006C25A0, thiscall (device)). It keeps its arts in a vector at +2CCh, 16 bytes each: a byte of flags (bit 0:
    // the hero knows it), at +4 and +6 where its picture of 64 x 64 stands on the screen, at +8 the art.
    uintptr_t g_draw = 0;
    void(__fastcall* g_origDraw)(void* page, void* edx, IDirect3DDevice7* device) = nullptr;
    Thiscall<uint32_t(void* stats, uint32_t art, uint32_t* level, uint32_t a)> g_artOf{};
    const Sig::Entry kSigs[] = {
        {"artPageDraw", "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 83 EC 5C 53 55 8B 6C 24 74 56 57 8B D9 55 89 5C 24 1C E8", 0,
            Sig::Take::Match, &g_draw},
        {"artLevelInPlay", "66 8B 0B 8D 44 3E 02 6A 00 81 C5 A8 03 00 00 50 51 8B CD E8", 20, Sig::Take::Rel32, &g_artOf},
    };

    void __fastcall draw(void* page, void* edx, IDirect3DDevice7* device)
    {
        g_origDraw(page, edx, device);
        constexpr size_t kArts = 0x2CC, kSize = 16, kFlags = 0x10, kStats = 0x3A8;
        constexpr uint16_t kFont = 1;                       // as the keys' names
        constexpr uint32_t kColor = 0xFFFFFF80, kShade = 0xC0000000;    // the levels' in the descriptions
        cObjectManager* objects = cObjectManager::instance();
        cCreature* hero = objects ? objects->hero() : nullptr;
        if (!Config::ui.artLevels || !device || !hero || !(at<uint8_t>(page, kFlags) & 1))
        {
            return;
        }
        const auto begin = at<uintptr_t>(page, kArts), end = at<uintptr_t>(page, kArts + 4);
        for (uintptr_t a = begin; begin && a + kSize <= end; a += kSize)
        {
            const void* art = reinterpret_cast<const void*>(a);
            uint32_t level = 0;
            if (!(at<uint8_t>(art, 0) & 1) || !(g_artOf(reinterpret_cast<uint8_t*>(hero) + kStats, at<uint16_t>(art, 8), &level, 0) & 0xFF) || !(level & 0xFFFF))
            {
                continue;
            }
            const std::wstring text = std::to_wstring(level & 0xFFFF);
            const int x = at<uint16_t>(art, 4) + 8, y = at<uint16_t>(art, 6) + 42;
            UiDraw::text(device, kFont, x + 1, y + 1, text.c_str(), kShade);
            UiDraw::text(device, kFont, x, y, text.c_str(), kColor);
        }
    }
}

void ArtPage::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Art page: its draw is not as expected, no levels on the arts");
        return;
    }
    Patch::begin();
    const bool hooked = Patch::hook(g_origDraw, g_draw, &draw, "arts' page");
    LOG("Art page: levels on the arts {}", Patch::commit() && hooked ? "on" : "off");
}
