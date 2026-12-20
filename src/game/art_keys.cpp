#include "game/art_keys.h"

#include "log.h"
#include "patch.h"
#include "sacred/object.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

// The spells page's input (cUI_SpellTab, ENG 006C1F30, thiscall (event), ret 4) takes a key press of the codes 0x10F
// to 0x114 (F1 to F6). The page keeps a slot of 0x10 bytes per art it shows (vector at +0x2CC): the art's id at +8
// (u16) and the key labelled on it at +0xC. With its input flag (+0x10 bit 4) on, a key over a slot while the inventory
// shows binds it to the slot's art (in the page and, by ENG 00580D00, in the hero's abilities), or clears the slot's
// key where it holds that key already; elsewhere it, as every key with the flag off, selects the art of the slot that
// holds the key (ENG 006C1AE0, by the slot's index). The page's slots take their keys from the hero's abilities as it
// shows (ENG 006C1E60, 00580C80).
namespace
{
    using namespace Sacred;

    // With the input flag off: `cmp di, 112h; ja` (ENG 006C23F7); with it on the test is 114h (006C2195).
    uintptr_t g_hiddenLast = 0;
    // The shown page's `mov dword ptr [edi+0Ch], 0` (ENG 006C2352, 7 bytes), edi the slot whose key was pressed.
    uintptr_t g_slotCleared = 0;

    constexpr uint16_t kLastKey = 0x114;            // F6
    constexpr uintptr_t kSlotArt = 8, kSlotKey = 0xC;
    // The hero's stats (creature +0x3A8): the abilities it knows, a vector {begin, end} at +0x102 of 0x16-byte entries,
    // the ability's id at +4 (u16) and at +8 a u16 whose high byte is its key, 1 to 6 for F1 to F6. Binding a key to
    // another ability clears it in the one that had it by `and word [entry+8], 0Fh` (ENG 00580D43).
    constexpr uintptr_t kStats = 0x3A8, kAbilities = 0x102, kAbilitySize = 0x16, kAbilityId = 4, kAbilityKey = 8;
    constexpr uint16_t kKeyCleared = 0x0F;

    const Sig::Entry kSigs[] = {
        {"spellPageHiddenKeys", "66 8B 78 06 66 81 FF 0E 01 89 7C 24 18 0F 86 ?? ?? ?? ?? 66 81 FF 12 01 0F 87", 19,
            Sig::Take::Match, &g_hiddenLast},
        {"spellPageSlotKeyCleared", "39 47 0C 75 1A C7 47 0C 00 00 00 00 5F C6 44 24 0F 01", 5, Sig::Take::Match,
            &g_slotCleared},
    };

    template <class T>
    T at(uintptr_t base, uintptr_t offset)
    {
        T value;
        std::memcpy(&value, reinterpret_cast<const void*>(base + offset), sizeof(value));
        return value;
    }

    // The hero's binding of the slot's art goes with the slot's key.
    void __cdecl unbind(const uint8_t* slot)
    {
        cObjectManager* objects = cObjectManager::instance();
        cCreature* hero = objects ? objects->hero() : nullptr;
        if (!hero)
        {
            return;
        }
        const uint16_t art = at<uint16_t>(reinterpret_cast<uintptr_t>(slot), kSlotArt);
        const uintptr_t stats = reinterpret_cast<uintptr_t>(hero) + kStats;
        const uintptr_t begin = at<uintptr_t>(stats, kAbilities), end = at<uintptr_t>(stats, kAbilities + 4);
        for (uintptr_t entry = begin; begin && entry + kAbilitySize <= end; entry += kAbilitySize)
        {
            if (at<uint16_t>(entry, kAbilityId) == art)
            {
                *reinterpret_cast<uint16_t*>(entry + kAbilityKey) &= kKeyCleared;
            }
        }
    }

    // Called in place of the slot's clearing (and two nops): the slot's key, then the hero's binding.
    __declspec(naked) void slotCleared()
    {
        __asm
        {
            mov dword ptr [edi + 0x0C], 0
            pushad
            push edi
            call unbind
            add esp, 4
            popad
            ret
        }
    }
}

void ArtKeys::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Art keys: the spells page's input is not there, a key taken off an art stays bound");
        return;
    }
    bool hidden = false;
    if (Patch::verify(g_hiddenLast, {0x66, 0x81, 0xFF, 0x12, 0x01}))
    {
        hidden = Patch::value<uint16_t>(g_hiddenLast + 3, kLastKey);
    }
    bool cleared = false;
    if (Patch::verify(g_slotCleared, {0xC7, 0x47, 0x0C, 0x00, 0x00, 0x00, 0x00}))
    {
        uint8_t code[7] = {0xE8, 0, 0, 0, 0, 0x90, 0x90};
        const int32_t rel =
            static_cast<int32_t>(reinterpret_cast<uintptr_t>(&slotCleared) - (g_slotCleared + 5));
        std::memcpy(code + 1, &rel, sizeof(rel));
        cleared = Patch::write(g_slotCleared, code, sizeof(code));
    }
    LOG("Art keys: a key taken off an art unbinds it {}, F5 and F6 with the page's input flag off {}",
        cleared ? "on" : "off", hidden ? "on" : "off");
}
