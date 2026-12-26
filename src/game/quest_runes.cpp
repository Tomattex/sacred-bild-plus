#include "game/quest_runes.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>
#include <iterator>

namespace
{
    // The picker (ENG 0045F410) writes its class's rune item types to the stack one by one: `mov dword [esp+n], type`.
    // A type without an art, as the Dwarf's list has one (0x1689), makes it draw again.
    struct Change
    {
        const char* pattern;    // the instruction
        uint16_t type;          // where its last four bytes, the type, start
        uint32_t from;
        uint32_t to;
    };
    constexpr uint32_t kDrawAgain = 0x1689;
    constexpr Change kChanges[] = {
        // The Seraphim's list: Lightning Strike (Battle Mage) -> Light.
        {"C7 84 24 90 00 00 00 21 15 00 00", 7, 0x1521, 0x1514},
        // The Battle Mage's: Companion of the Woods (Wood Elf) -> Cataract of Agility, Strength of Faith (Seraphim) ->
        // Lightning Strike.
        {"C7 84 24 C4 01 00 00 01 15 00 00", 7, 0x1501, 0x151B},
        {"C7 84 24 E0 01 00 00 15 15 00 00", 7, 0x1515, 0x1521},
        // The Dark Elf's: Call of the Ancestors (Wood Elf) -> none, the list has all of his.
        {"C7 84 24 78 01 00 00 29 15 00 00", 7, 0x1529, kDrawAgain},
        // The Wood Elf's: Cataract of Agility (Battle Mage) -> Companion of the Woods, a rune without an art -> Call of
        // the Ancestors.
        {"C7 84 24 38 01 00 00 1B 15 00 00", 7, 0x151B, 0x1501},
        {"C7 84 24 60 01 00 00 BC 15 00 00", 7, 0x15BC, 0x1529},
        // The Dwarf's Spiral Projectile and the Daemon's Servant -> none: their arts (1088, 68) are in neither of the game's
        // tables, so nobody can read them.
        {"C7 84 24 DC 00 00 00 90 16 00 00", 7, 0x1690, kDrawAgain},
        {"C7 44 24 48 03 16 00 00", 4, 0x1603, kDrawAgain},
    };
}

void QuestRunes::install()
{
    int changed = 0;
    for (const Change& c : kChanges)
    {
        uintptr_t type = 0;
        const Sig::Entry sig[] = {{"quest rune", c.pattern, c.type, Sig::Take::Match, &type}};
        if (Sig::resolve(sig) == 0 && Patch::imm32(type, c.from, c.to))
        {
            ++changed;
        }
    }
    LOG("Quest runes: {} of {} runes the hero could not use taken out of the quests' rewards", changed, std::size(kChanges));
}
