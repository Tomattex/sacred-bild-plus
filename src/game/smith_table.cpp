#include "game/smith_table.h"

#include "game/containers.h"
#include "game/notices.h"
#include "game/own_text.h"
#include "game/sound_events.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <string>

namespace
{
    using namespace Sacred;

    // The smith's window: four sockets from +4C4h, 10Ch bytes each, his tier (0 .. 5) at +15Ch. The interface's manager has it at +8Ch.
    constexpr size_t kWaiting = 0x4C4, kSocketStride = 0x10C, kTier = 0x15C, kWindow = 0x8C, kShown = 0x10;
    // An item: the kinds of its eight sockets at +124h (1 bronze, 2 silver, 3 and 4 gold), the records of what is in them, 82h bytes
    // each, from [+100h] to [+104h]. The first record goes with the first kind, and so on.
    constexpr size_t kKinds = 0x124, kFilled = 0x100, kRecord = 0x82, kSockets = 8;

    // The work fills the sockets (ENG 006A2755: thiscall on the item (what goes in, the smith's tier)), what waits in edi + 4C4h, .. .
    using FillFn = uint32_t(__fastcall*)(uint8_t* item, void* edx, uint32_t what, uint32_t tier);
    uintptr_t g_fillCall = 0, g_fill = 0;
    // The text of an empty socket's tooltip (006A3CE5: thiscall on the texts (9949)); the socket is at [esp + 14h] before the pushes,
    // the item's id in ebp.
    struct String
    {
        const wchar_t *begin, *end, *room;
    };
    using TextFn = const String*(__fastcall*)(void* texts, void* edx, uint32_t id);
    uintptr_t g_hintCall = 0, g_text = 0;
    // The backpack drops an item that is clicked with Shift where no window takes it (006C045E: which item lies there; none: nothing).
    using ItemAtFn = uint32_t(__fastcall*)(cContainer* backpack, void* edx, uint32_t cell, uint32_t anywhere);
    uintptr_t g_dropCall = 0, g_itemAt = 0;

    Cdecl<uint8_t*()> g_manager{};
    Cdecl<void*()> g_containers{};
    // From one of the game's grids into another's free place (005DECC0, thiscall (from, to, item, hero)).
    Thiscall<uint8_t(void* containers, uint32_t from, uint32_t to, uint32_t item, uint32_t hero)> g_move{};
    // The window gives back what waits and what lies on the table (006A3080), and shows the sockets of an item (006A2470).
    Thiscall<void(uint8_t* window)> g_giveBack{};
    Thiscall<void(uint8_t* window, uint32_t item)> g_showSockets{};

    constexpr const char* kFill = "8A 8F 5C 01 00 00 51 50 8B CB E8 ?? ?? ?? ?? 8B C6 33 D2 89 10 89 50 04";
    constexpr const char* kHint = "6A 01 68 09 02 00 00 83 C7 30 83 C2 50 6A 00 68 DD 26 00 00 89 BC 24 80 00 00 00 89 94 24 84 00 00 00 E8";
    constexpr const char* kDrop = "8B 44 24 20 6A 01 50 8B CE E8 ?? ?? ?? ?? 8B F8 3B FB 0F 84 ?? ?? ?? ?? 6A 01 57 8B CE E8";
    constexpr const char* kMove = "56 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? C6 44 24 13 01 E9 ?? ?? ?? ?? 39 5D 04";
    constexpr const char* kLay = "8B CD E8 ?? ?? ?? ?? 8B 4C 24 60 8B 54 24 18 8B 74 24 14 8B 44 24 1C 6A 01 51 8B 8D 54 01 00 00 52 56 50 E8 ?? ?? ?? ?? "
                                 "56 8B CD E8";
    const Sig::Entry kSigs[] = {
        {"smithFillCall", kFill, 10, Sig::Take::Match, &g_fillCall},
        {"smithFill", kFill, 11, Sig::Take::Rel32, &g_fill},
        {"smithHintCall", kHint, 34, Sig::Take::Match, &g_hintCall},
        {"smithHintText", kHint, 35, Sig::Take::Rel32, &g_text},
        {"backpackDropCall", kDrop, 9, Sig::Take::Match, &g_dropCall},
        {"backpackItemAt", kDrop, 10, Sig::Take::Rel32, &g_itemAt},
        {"containersOfSmith", kMove, 2, Sig::Take::Rel32, &g_containers},
        {"containersMove", kMove, 9, Sig::Take::Rel32, &g_move},
        {"smithGiveBack", kLay, 3, Sig::Take::Rel32, &g_giveBack},
        {"smithShowSockets", kLay, 44, Sig::Take::Rel32, &g_showSockets},
        {"interfaceManagerOfSmith", "50 51 52 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B 4C 24 14 8B 44 24 18 41 05 0C 01 00 00", 4, Sig::Take::Rel32, &g_manager},
    };

    template <class T>
    T at(const void* base, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
        return value;
    }

    uint8_t* smithWindow()
    {
        const uint8_t* manager = g_manager();
        auto* window = manager ? at<uint8_t*>(manager, kWindow) : nullptr;
        return window && (window[kShown] & 1) ? window : nullptr;
    }

    // Before a socket is filled its kind changes places with the one that the game is about to fill.
    void __cdecl choose(uint8_t* item, const uint8_t* window, const uint8_t* waiting)
    {
        const size_t chosen = static_cast<size_t>(waiting - window - kWaiting) / kSocketStride;
        const size_t next = (at<uint32_t>(item, kFilled + 4) - at<uint32_t>(item, kFilled)) / kRecord;
        if (chosen < kSockets && next < chosen)
        {
            std::swap(item[kKinds + chosen], item[kKinds + next]);
        }
    }

    __declspec(naked) void fillStub()
    {
        __asm
        {
            push ecx
            push esi
            push edi
            push ecx
            call choose
            add esp, 0Ch
            pop ecx
            jmp g_fill
        }
    }

    const String* __cdecl hint(const String* said, uint32_t id, uint32_t socket)
    {
        cObjectManager* objects = cObjectManager::instance();
        const cObject* item = objects ? objects->object(id) : nullptr;
        const uint8_t* window = smithWindow();
        const uint8_t kind = item && socket < kSockets ? reinterpret_cast<const uint8_t*>(item)[kKinds + socket] : 0;
        if (!said || !said->begin || !window || kind < 1 || kind > 4)
        {
            return said;
        }
        constexpr OwnText::Id kNames[] = {OwnText::Id::socketBronze, OwnText::Id::socketSilver, OwnText::Id::socketGold, OwnText::Id::socketGold};
        constexpr int kMore[] = {1, 3, 9, 9};
        wchar_t more[256];
        std::swprintf(more, std::size(more), OwnText::get(OwnText::Id::socketMore), OwnText::get(kNames[kind - 1]), kMore[kind - 1] + window[kTier]);
        static std::wstring text;
        static String shown;
        text = std::wstring(said->begin) + L"\n" + more;
        shown = {text.c_str(), text.c_str() + text.size(), text.c_str() + text.size() + 1};
        return &shown;
    }

    __declspec(naked) void hintStub()
    {
        __asm
        {
            push dword ptr [esp + 4]
            call g_text
            push dword ptr [esp + 14h + 14h]    // the four pushed and the return address, then 14h
            push ebp
            push eax
            call hint
            add esp, 0Ch
            ret 4
        }
    }

    bool hasSockets(cObject* item)
    {
        // The item's query (its table's +24h, thiscall (what, 0)): 0Eh the number of its sockets.
        using AskFn = uint32_t(__fastcall*)(cObject* item, void* edx, uint32_t what, uint32_t zero);
        const auto ask = reinterpret_cast<AskFn>((*reinterpret_cast<const uintptr_t**>(item))[0x24 / 4]);
        constexpr uint32_t kWorked[] = {5, 6, 13, 17, 18, 19, 21, 22, 23, 24, 25, 33};      // the weapons, the shields and the armour
        const uint32_t category = Containers::category(item->type);
        return std::find(std::begin(kWorked), std::end(kWorked), category) != std::end(kWorked) && ask(item, nullptr, 0x0E, 0) != 0;
    }

    void refuse(OwnText::Id why)
    {
        SoundEvents::refused();
        Notices::answer(OwnText::get(why));
    }

    void lay(uint8_t* window, const cContainer* backpack, uint32_t id)
    {
        cObjectManager* objects = cObjectManager::instance();
        cObject* item = objects ? objects->object(id) : nullptr;
        const cContainer* table = Containers::get(cContainer::smith);
        if (!item || !table)
        {
            return;
        }
        if (!hasSockets(item))
        {
            refuse(OwnText::Id::noSockets);
            return;
        }
        const uint32_t hero = backpack->index;
        for (uint32_t i = 0; i < table->count(); ++i)
        {
            const uint32_t there = table->cells[i].item;
            if (there && !g_move(g_containers(), cContainer::smith, hero, there, hero))
            {
                refuse(OwnText::Id::noRoomBack);
                return;
            }
        }
        g_giveBack(window);
        if (g_move(g_containers(), hero, cContainer::smith, id, hero))
        {
            g_showSockets(window, id);
        }
    }

    uint32_t __fastcall itemToDrop(cContainer* backpack, void*, uint32_t cell, uint32_t anywhere)
    {
        const uint32_t item = reinterpret_cast<ItemAtFn>(g_itemAt)(backpack, nullptr, cell, anywhere);
        uint8_t* window = item ? smithWindow() : nullptr;
        if (!window)
        {
            return item;
        }
        lay(window, backpack, item);
        return 0;
    }
}

void SmithTable::install()
{
    const bool ok = Sig::resolve(kSigs) == 0 && Patch::redirectCall(g_fillCall, reinterpret_cast<const void*>(&fillStub)) &&
        Patch::redirectCall(g_hintCall, reinterpret_cast<const void*>(&hintStub)) &&
        Patch::redirectCall(g_dropCall, reinterpret_cast<const void*>(&itemToDrop));
    LOG("Smith's table: the chosen sockets, their kinds and Shift {}", ok ? "on" : "off");
}
