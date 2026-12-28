#include "game/bag_marks.h"

#include "config/ui.h"
#include "game/containers.h"
#include "game/item_quality.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cstring>
#include <iterator>

namespace
{
    using namespace Sacred;

    // The grid's drawing gives a taken cell its color (ENG 005DCBBC: `mov edi, 403D59ABh`), the container in ebp, the cell's number at
    // [esp + 18h]; what follows changes it for a quest's item, one that can't be used, ... and keeps al.
    uintptr_t g_color = 0;
    // The pick-up puts the item into the backpack (ENG 00558F71, thiscall (cell, item, width, height, 1)).
    uintptr_t g_pickCall = 0;
    Thiscall<uint32_t(cContainer* container, uint32_t cell, uint32_t item, uint32_t width, uint32_t height, uint32_t net)> g_put{};
    constexpr const char* kPick = "8B 4C 24 18 8B 54 24 1C 8B 44 24 20 6A 01 51 8B 4C 24 30 52 53 50 E8";
    const Sig::Entry kSigs[] = {
        {"cellColor", "8A D0 80 E2 02 80 FA 02 75 05 BF AB 59 3D 40 8A C8 80 E1 04 80 F9 04 75 05", 10, Sig::Take::Match, &g_color},
        {"pickUpPutCall", kPick, 22, Sig::Take::Match, &g_pickCall},
        {"pickUpPut", kPick, 23, Sig::Take::Rel32, &g_put},
    };

    // New items; the game's thread adds them, the drawing reads them.
    uint32_t g_new[64] = {};
    size_t g_next = 0;
    SRWLOCK g_lock = SRWLOCK_INIT;

    bool isNew(uint32_t item)
    {
        AcquireSRWLockShared(&g_lock);
        const bool found = std::find(std::begin(g_new), std::end(g_new), item) != std::end(g_new);
        ReleaseSRWLockShared(&g_lock);
        return found;
    }

    constexpr uint32_t kBlue = 0x403D59AB, kNew = 0x60FFFFA0;

    uint32_t __cdecl colorOf(const cContainer* container, uint32_t cell)
    {
        if (cell >= std::min<uint32_t>(container->count(), std::size(container->cells)))
        {
            return kBlue;
        }
        const cContainer::Cell& part = container->cells[cell];
        const uint32_t first = part.item ? cell : part.row * container->columns + part.column;
        const uint32_t id = first < std::size(container->cells) ? container->cells[first].item : 0;
        if (!id)
        {
            return kBlue;
        }
        if (isNew(id))
        {
            return kNew;
        }
        cObjectManager* objects = Config::ui.qualityCells ? cObjectManager::instance() : nullptr;
        switch (ItemQuality::of(objects ? objects->object(id) : nullptr))
        {
        case ItemQuality::Kind::common: return 0x58C8C8C8;
        case ItemQuality::Kind::rare: return 0x50B8A030;
        case ItemQuality::Kind::unique: return 0x70E08018;
        case ItemQuality::Kind::set: return 0x5018B828;
        default: return kBlue;
        }
    }

    __declspec(naked) void colorStub()
    {
        __asm
        {
            push eax
            push ecx
            push edx
            push dword ptr [esp + 0Ch + 4 + 18h]    // the cell, over the three and the return address
            push ebp
            call colorOf
            add esp, 8
            mov edi, eax
            pop edx
            pop ecx
            pop eax
            ret
        }
    }

    uint32_t __fastcall pickUp(cContainer* container, void*, uint32_t cell, uint32_t item, uint32_t width, uint32_t height, uint32_t net)
    {
        const uint32_t before = g_put(container, cell, item, width, height, net);
        if (container && container == Containers::backpack() && item)
        {
            AcquireSRWLockExclusive(&g_lock);
            g_new[g_next++ % std::size(g_new)] = item;
            ReleaseSRWLockExclusive(&g_lock);
        }
        return before;
    }
}

void BagMarks::seen(uint32_t item)
{
    AcquireSRWLockExclusive(&g_lock);
    std::replace(std::begin(g_new), std::end(g_new), item, 0u);
    ReleaseSRWLockExclusive(&g_lock);
}

void BagMarks::closed()
{
    AcquireSRWLockExclusive(&g_lock);
    std::fill(std::begin(g_new), std::end(g_new), 0u);
    ReleaseSRWLockExclusive(&g_lock);
}

void BagMarks::install()
{
    if (Sig::resolve(kSigs) != 0 || !Patch::redirectCall(g_pickCall, reinterpret_cast<const void*>(&pickUp)))
    {
        LOG("Bag marks: the grid's drawing is not as expected, its colors stay");
        return;
    }
    uint8_t code[5] = {0xE8};
    const auto distance = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&colorStub) - (g_color + sizeof(code)));
    std::memcpy(code + 1, &distance, sizeof(distance));
    LOG("Bag marks: new items {}, colors by quality {}", Patch::write(g_color, code, sizeof(code)) ? "on" : "off", Config::ui.qualityCells ? "on" : "off");
}
