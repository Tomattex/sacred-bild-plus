#include "game/ground_items.h"

#include "config/ui.h"
#include "game/containers.h"
#include "game/item_lines.h"
#include "game/item_quality.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/mouse.h"
#include "sacred/object.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <atomic>
#include <cstring>

#include <string>

namespace
{
    using namespace Sacred;

    // The engine's cursor over an item in the world writes its name beside it (ENG 00612728: `mov edx, [edi]; push 0; push 2; mov ecx,
    // edi`, the item in edi), then goes on to the cursor's picture.
    uintptr_t g_name = 0, g_nameGo = 0, g_nameEnd = 0;
    // The manager's tooltip for a text of our own, as effects_bar.cpp's, and the game's string: its memory (008321A0) and its end (0041DEB0,
    // thiscall).
    struct String
    {
        wchar_t* begin;
        wchar_t* end;
        wchar_t* room;
    };
    Thiscall<uint32_t(cUI_Manager* self, int x, int y, const String* text, uint32_t object, uint32_t flags, uint32_t show)> g_tooltip{};
    constexpr uint32_t kTooltipFlags = 0xB, kSmallFont = 0x8000;
    Cdecl<void*(uint32_t size)> g_alloc{};
    Thiscall<void(String* text)> g_free{};
    // An item writes its description into a string (its vtable's 17th function, thiscall (text, a socket's record, 0, what to write)):
    // all but the hint what a click does in the backpack.
    using DescribeFn = void(__fastcall*)(cObject* item, void* edx, String* text, void* socket, uint32_t a, uint32_t what);
    constexpr size_t kDescribe = 17;
    constexpr uint32_t kAll = 0x5F, kHint = 0x08, kPotion = 9;

    constexpr const char* kName = "85 FF 74 77 8B 17 6A 00 6A 02 8B CF FF 52 24 8B D8 E8";
    constexpr const char* kHorse = "6A 10 C6 84 24 0C 01 00 00 02 E8 ?? ?? ?? ?? 8D 48 10 89 44 24 20 89 44 24 24 89 4C 24 28 83 C4 04 66 C7 00 00 00";
    const Sig::Entry kSigs[] = {
        {"groundItemName", kName, 4, Sig::Take::Match, &g_name},
        {"groundItemNameEnd", "8B 45 20 85 C0 0F 84 ?? ?? ?? ?? 50 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 85 C0 0F 84 ?? ?? ?? ?? 8B 38 E8", 7, Sig::Take::Rel32,
            &g_nameEnd},
        {"gameAlloc", kHorse, 11, Sig::Take::Rel32, &g_alloc},
        {"gameStringEnd", "8D 4C 24 1C C7 84 24 08 01 00 00 04 00 00 00 E8 ?? ?? ?? ?? C7 84 24 08 01 00 00 FF FF FF FF 8A 44 24 17", 16, Sig::Take::Rel32,
            &g_free},
        {"groundItemTooltip", "8B 91 28 01 00 00 66 8B 41 54 56 8B B1 24 01 00 00 2B D6 25 FF FF 00 00 C1 FA 02 3B C2 73 ?? 8B CE 8B 34 81 85 F6 74 ?? 57 6A "
                              "FF 8B CE E8 ?? ?? ?? ?? 8B 7C 24 1C 8B CE 57 E8 ?? ?? ?? ?? F7 C7 00 80 00 00 5F 74 04 6A 07 EB 02 6A 01",
            0, Sig::Take::Match, &g_tooltip},
    };

    std::atomic<uint32_t> g_pointed{0};     // the item under the cursor since the last frame of the interface

    // Gold is an object of these types, no item: its name with how much it is says all.
    bool isGold(uint32_t type) { return type >= 0x140C && type <= 0x140F; }

    bool __cdecl pointed(const cObject* item)
    {
        if (!Config::ui.groundItems || isGold(item->type))
        {
            return false;
        }
        g_pointed = item->id;
        return true;
    }

    __declspec(naked) void nameStub()
    {
        __asm
        {
            push edi
            call pointed
            add esp, 4
            test al, al
            jz name
            jmp dword ptr [g_nameEnd]
        name:
            mov edx, [edi]
            push 0
            push 2
            jmp dword ptr [g_nameGo]
        }
    }

    // Whether a type is an item one can pick up, by its category.
    bool isItem(uint32_t category) { return (category >= 5 && category <= 8) || category == 13 || (category >= 17 && category <= 25) || category == 33; }

    void look(std::vector<GroundItems::Valuable>& found)
    {
        constexpr float kUnitsPerCell = 53.66563f;
        constexpr size_t kTable = 4, kMost = 400000;
        constexpr uint32_t kGone = 0x10;
        const cObjectManager* objects = cObjectManager::instance();
        if (!objects)
        {
            return;
        }
        cObject* const* range[2];
        std::memcpy(range, reinterpret_cast<const uint8_t*>(objects) + kTable, sizeof(range));
        const size_t count = range[0] && range[1] > range[0] ? static_cast<size_t>(range[1] - range[0]) : 0;
        for (size_t i = 0; i < std::min(count, kMost); ++i)
        {
            const cObject* object = range[0][i];
            if (!object || !object->sector || !object->x || !object->y || !isItem(Containers::category(object->type)))
            {
                continue;
            }
            uint32_t flags;
            std::memcpy(&flags, reinterpret_cast<const uint8_t*>(object) + 0x14, sizeof(flags));
            const ItemQuality::Kind kind = flags & kGone ? ItemQuality::Kind::none : ItemQuality::of(object);
            if (kind == ItemQuality::Kind::unique || kind == ItemQuality::Kind::set)
            {
                found.push_back({object->x / kUnitsPerCell, object->y / kUnitsPerCell, kind == ItemQuality::Kind::set ? 0xFF00FF00 : 0xFFFF8000});
            }
        }
    }

    // The game's thread changes the table meanwhile.
    bool tryLook(std::vector<GroundItems::Valuable>& found)
    {
        __try
        {
            look(found);
            return true;
        }
        __except (EXCEPTION_EXECUTE_HANDLER)
        {
            return false;
        }
    }
}

namespace
{
    // An item's description, as the backpack writes it but for the hint what a click there does.
    std::wstring describe(cObject* item)
    {
        constexpr uint32_t kRoom = 0x10;
        auto* buffer = static_cast<wchar_t*>(g_alloc(kRoom));
        if (!buffer)
        {
            return {};
        }
        *buffer = 0;
        String text{buffer, buffer, buffer + kRoom / sizeof(wchar_t)};
        // What a potion does stands in the hint, over what a click does in the backpack.
        const bool potion = Containers::category(item->type) == kPotion;
        const uint32_t what = potion ? kAll : kAll & ~kHint;
        ItemLines::found(item);
        reinterpret_cast<DescribeFn>(const_cast<void*>(reinterpret_cast<void* const*>(item->vtable)[kDescribe]))(item, nullptr, &text, nullptr, 0, what);
        ItemLines::found(nullptr);
        std::wstring all(text.begin, text.end);
        g_free(&text);
        if (const size_t hint = potion ? all.rfind(L'\n') : std::wstring::npos; hint != std::wstring::npos)
        {
            all.erase(hint);
        }
        return all;
    }
}

void GroundItems::show(cUI_Manager* manager, cObject* const* items, size_t count, int x, int y, std::wstring first)
{
    if (!g_tooltip || !g_alloc || !g_free)
    {
        return;
    }
    std::wstring all = std::move(first);
    for (size_t i = 0; i < count; ++i)
    {
        const std::wstring one = describe(items[i]);
        if (!one.empty())
        {
            all += (all.empty() ? L"" : L"\n\\cFFFFFFFF\n") + one;
        }
    }
    if (!all.empty())
    {
        const String text{all.data(), all.data() + all.size(), all.data() + all.size() + 1};
        // In the small font where it gets long, as the game does it for its own.
        const bool small = count > 1 || all.size() > 700;
        g_tooltip(manager, x, y, &text, items[0]->id, kTooltipFlags | (small ? kSmallFont : 0), 1);
    }
}

void GroundItems::requestTooltip(cUI_Manager* manager)
{
    const uint32_t id = g_pointed.exchange(0);
    cObjectManager* objects = id ? cObjectManager::instance() : nullptr;
    cObject* item = objects ? objects->object(id) : nullptr;
    const cMouse* mouse = item ? cMouse::instance() : nullptr;
    if (mouse && manager && (manager->flags & cUI_Manager::inGame))
    {
        show(manager, &item, 1, mouse->x + 24, mouse->y + 16);
    }
}

const std::vector<GroundItems::Valuable>& GroundItems::valuables()
{
    constexpr ULONGLONG kRest = 500;
    static std::vector<Valuable> s_found;
    static ULONGLONG s_next = 0;
    if (const ULONGLONG now = GetTickCount64(); now >= s_next)
    {
        s_next = now + kRest;
        s_found.clear();
        if (!Config::ui.mapValuables || !tryLook(s_found))
        {
            s_found.clear();
        }
    }
    return s_found;
}

void GroundItems::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Ground items: the cursor's code is not as expected, they show their names only");
        return;
    }
    g_nameGo = g_name + 6;
    uint8_t code[6] = {0xE9, 0, 0, 0, 0, 0x90};
    const auto distance = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&nameStub) - (g_name + 5));
    std::memcpy(code + 1, &distance, sizeof(distance));
    LOG("Ground items: their description under the cursor {}", Patch::write(g_name, code, sizeof(code)) ? "on" : "off");
}
