#include "game/quest_lines.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>

// A quest's log entry (0x174 bytes, the quest manager's +0x424) keeps its title at +0x24 and ten lines at +0x28
// (QuestBook, ENG 00496080). The book's builder (sdk_JOURNAL_BUILD, ENG 006B07E0) makes each entry an item of 0x40
// bytes: the title, the first line (+4) and ten slots (+8) that it fills with the other nine lines, each once. The
// page's text (ENG 006B1FF0) writes the first line, then the slots from +8 while `[esp+14h]` counts 8 down
// (ENG 006B2232): the ninth slot, the entry's tenth line, was never written. Every book's builder clears the ten slots.
namespace
{
    uintptr_t g_slotCount = 0;  // `mov dword ptr [esp+14h], 8`
    constexpr uint8_t kSlots = 9;

    const Sig::Entry kSigs[] = {
        // `add esi, 8; mov dword ptr [esp+14h], 8; cmp dword ptr [esi], 0; je`
        {"bookItemLineCount", "83 C6 08 C7 44 24 14 08 00 00 00 83 3E 00 74", 3, Sig::Take::Match, &g_slotCount},
    };
}

void QuestLines::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Quest lines: the book's page is not there, a quest's tenth line stays unshown");
        return;
    }
    if (Patch::verify(g_slotCount, {0xC7, 0x44, 0x24, 0x14, 0x08, 0x00, 0x00, 0x00}) &&
        Patch::value<uint8_t>(g_slotCount + 4, kSlots))
    {
        LOG("Quest lines: the book shows all ten lines of a quest");
    }
    else
    {
        LOG("Quest lines: patch site not as expected, left alone");
    }
}
