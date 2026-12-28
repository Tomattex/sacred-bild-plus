#include "game/item_sounds.h"

#include "config/game.h"
#include "game/bag_marks.h"
#include "game/containers.h"
#include "game/item_quality.h"
#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/mouse.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

namespace
{
    using namespace Sacred;
    using W = cUI_Manager::Window;

    Cdecl<void*()> g_sound{};
    // The game's own events of sound (ENG 0067A7A0, thiscall (group, event, three values, ...)): 9, 1 with an item's category is the
    // backpack's sound of an item put down, 14, 2, 1 with 0 or 1 the backpack's of closing or opening.
    using EventFn = uint32_t(void* sound, uint32_t group, uint32_t event, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e, uint32_t f,
        uint32_t g, uint32_t h);
    Thiscall<EventFn> g_event{};
    Thiscall<uint32_t(void* sound, uint32_t id, uint32_t force, float pitch, float pan, uint32_t placed, uint32_t object, float reach,
        uint32_t loop, uint32_t a)> g_play{};

    // The items page posts its event as it shows (ENG 006C0108: `push 0`, the value).
    uintptr_t g_openValue = 0;
    // A Shift click moves an item from one container to another (ENG 005DECC0, thiscall (from, to, the item, the player) -> whether it
    // did): from the backpack (006C02CE), from the stash (006AD285).
    uintptr_t g_storeCall = 0, g_fetchCall = 0;
    Thiscall<uint8_t(void* containers, uint32_t from, uint32_t to, uint32_t item, uint32_t player)> g_move{};
    // The drop of a dead creature or an opened chest (ENG 00559BF0) posts 9, C0h for each item but the runes, which nothing answers; the
    // item is at [esp + 14h] of its frame.
    uintptr_t g_dropCall = 0;

    constexpr const char* kShown = "6A 00 6A 00 6A 00 6A 00 6A 00 6A 00 6A 00 6A 01 6A 02 6A 0E E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 66 8B 86 58 01 00 00";
    constexpr const char* kStore = "56 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? C6 44 24 13 01 E9 ?? ?? ?? ?? 39 5D 04";
    constexpr const char* kDrop = "25 FF 00 00 00 50 68 C0 00 00 00 6A 09 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? F6 C4 20";
    const Sig::Entry kSigs[] = {
        {"backpackShownValue", kShown, 13, Sig::Take::Match, &g_openValue},
        {"itemSoundSystem", kShown, 21, Sig::Take::Rel32, &g_sound},
        {"itemSoundEvent", kShown, 28, Sig::Take::Rel32, &g_event},
        {"backpackStoreCall", kStore, 8, Sig::Take::Match, &g_storeCall},
        {"containersMove", kStore, 9, Sig::Take::Rel32, &g_move},
        {"stashFetchCall", "51 6A 11 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? B0 01 E9", 10, Sig::Take::Match, &g_fetchCall},
        {"dropEventCall", kDrop, 20, Sig::Take::Match, &g_dropCall},
        {"itemPlaySfx", "68 74 1B 00 00 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? EB 20", 13, Sig::Take::Rel32, &g_play},
    };

    cObject* object(uint32_t id)
    {
        cObjectManager* objects = cObjectManager::instance();
        return objects && id ? objects->object(id) : nullptr;
    }

    void itemMoves(uint32_t id)
    {
        const cObject* item = object(id);
        void* sound = item ? g_sound() : nullptr;
        if (sound)
        {
            g_event(sound, 9, 1, Containers::category(item->type), 0, 0, 0, 0, 0, 0, 0);
        }
    }

    uint8_t __fastcall move(void* containers, void*, uint32_t from, uint32_t to, uint32_t item, uint32_t player)
    {
        const uint8_t moved = g_move(containers, from, to, item, player);
        if (moved)
        {
            itemMoves(item);
        }
        return moved;
    }

    void __cdecl dropped(const cObject* item, uint32_t type)
    {
        cObjectManager* objects = cObjectManager::instance();
        const cCreature* hero = objects ? objects->hero() : nullptr;
        if (!Config::game.valuableDrops || !item || item->type != type || !hero)
        {
            return;
        }
        // The rune's chime, at its own pitch at 0.5: the rate is the pitch plus a half. From the hero: a sound placed at something that
        // makes none itself, like a chest, is silent.
        constexpr uint32_t kChime = 7028;
        const ItemQuality::Kind kind = ItemQuality::of(item);
        void* sound = kind == ItemQuality::Kind::unique || kind == ItemQuality::Kind::set ? g_sound() : nullptr;
        if (sound)
        {
            g_play(sound, kChime, 0, kind == ItemQuality::Kind::unique ? 0.68f : 0.33f, 0.5f, 1, hero->id, 1.0f, 0, 0);
        }
    }

    __declspec(naked) void dropStub()
    {
        __asm
        {
            pushad
            push esi                                        // the item's type
            push dword ptr [esp + 20h + 4 + 2Ch + 14h]      // the item
            call dropped
            add esp, 8
            popad
            jmp dword ptr [g_event]
        }
    }
    bool g_on = false;
}

uint32_t ItemSounds::held()
{
    const cMouse* mouse = g_on ? cMouse::instance() : nullptr;
    const void* item = mouse ? mouse->heldItem : nullptr;
    struct Held
    {
        uint16_t what, category;
        uint32_t id;
    } held{};
    if (item)
    {
        std::memcpy(&held, item, sizeof(held));
    }
    return held.what == 1 ? held.id : 0;
}

void ItemSounds::handled(const UiWindows::Owner& owner, uint32_t before)
{
    const uint32_t now = held();
    if (now == before || owner.kind != UiWindows::Kind::Window)
    {
        return;
    }
    if (now)
    {
        BagMarks::seen(now);
    }
    switch (owner.window())
    {
    case W::inventory:
    case W::equipment:      // these sound of what is put down
        if (before)
        {
            return;
        }
        break;
    case W::chest:
    case W::blacksmith:
    case W::master:
    case W::cube:
    case W::trade:
        break;
    default:
        return;
    }
    itemMoves(before ? before : now);
}

void ItemSounds::frame()
{
    static bool s_open = false;
    const bool open = g_on && UiState::mode() == UiState::Mode::Game && UiState::shown(W::inventory);
    if (s_open && !open && UiState::mode() == UiState::Mode::Game)
    {
        BagMarks::closed();
        void* sound = g_on ? g_sound() : nullptr;
        if (sound)
        {
            g_event(sound, 14, 2, 1, 0, 0, 0, 0, 0, 0, 0);
        }
    }
    s_open = open;
}

void ItemSounds::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Item sounds: not as expected, they stay as the game has them");
        return;
    }
    const bool ok = Patch::verify(g_openValue, {0x00}) && Patch::value<uint8_t>(g_openValue, 1) &&
        Patch::redirectCall(g_storeCall, reinterpret_cast<const void*>(&move)) && Patch::redirectCall(g_fetchCall, reinterpret_cast<const void*>(&move)) &&
        Patch::redirectCall(g_dropCall, reinterpret_cast<const void*>(&dropStub));
    g_on = ok;
    LOG("Item sounds: the backpack's, moved items and valuable drops {}", ok ? "on" : "off");
}
