#include "game/item_notes.h"

#include "game/containers.h"
#include "game/language.h"
#include "game/own_text.h"
#include "game/potions.h"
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

    // --- The hint line (ENG 005C6CAB), the item in ebx. A potion's: `push 1012; mov ecx, esi; call text; ...; push eax; push color; push
    // format; jmp write`; a book's the same with 1011. ---
    uintptr_t g_potionHint = 0, g_bookHint = 0, g_write = 0;
    constexpr uint32_t kUseText = 1012, kReadText = 1011;
    constexpr wchar_t kFormat[] = L"\\c%x%s";       // the game's
    constexpr const wchar_t* kNote = L"\\cffffff80";    // the color of the tooltips' level lines
    constexpr const wchar_t* kWarning = L"\\cffff6347"; // the game's red
    constexpr const wchar_t* kHint = L"\\cffafafaf";

    const Sig::Entry kHintSigs[] = {
        {"potionHint", "68 F4 03 00 00 8B CE E8 ?? ?? ?? ?? 8B 00 50 68 AF AF AF FF 68 ?? ?? ?? ?? EB 6D 83 F8 1C 75 22", 0, Sig::Take::Match,
            &g_potionHint},
        {"bookHint", "68 F3 03 00 00 8B CE E8 ?? ?? ?? ?? 8B 00 50 68 AF AF AF FF 68 ?? ?? ?? ?? EB 26", 0, Sig::Take::Match, &g_bookHint},
        {"itemHintWrite", "8B 4C 24 1C 51 E8 ?? ?? ?? ?? 8B 54 24 20 83 C4 10 8D 04 42 89 44 24 10 33 C9 66 39 AC 24", 0, Sig::Take::Match,
            &g_write},
    };

    template <class... Args>
    std::wstring filled(OwnText::Id id, Args... args)
    {
        wchar_t text[256];
        std::swprintf(text, std::size(text), OwnText::get(id), args...);
        return text;
    }

    // The game copies them at once.
    const wchar_t* __cdecl potionText(const cObject* item)
    {
        thread_local std::wstring s_text;
        s_text.clear();
        if (const int seconds = Potions::seconds(item))
        {
            const int bonus = Potions::kind(item) == Potions::Kind::mentor ? Potions::mentorBonus() : 0;
            s_text = kNote + (bonus ? filled(OwnText::Id::potionExperience, bonus, seconds) : filled(OwnText::Id::potionLasts, seconds)) + L"\n" + kHint;
        }
        s_text += Language::text(std::to_string(kUseText).c_str());
        return s_text.c_str();
    }

    const wchar_t* __cdecl bookText(const cObject* item)
    {
        thread_local std::wstring s_text;
        s_text.clear();
        const cContainer* pack = Containers::backpack();
        if (pack && std::find(pack->booksBegin, pack->booksEnd, item->type) != pack->booksEnd)
        {
            s_text = kWarning + std::wstring(OwnText::get(OwnText::Id::bookRead)) + L"\n" + kHint;
        }
        s_text += Language::text(std::to_string(kReadText).c_str());
        return s_text.c_str();
    }

    __declspec(naked) void potionHint()
    {
        __asm
        {
            push ebx
            call potionText
            add esp, 4
            push eax
            push 0FFAFAFAFh
            push offset kFormat
            jmp dword ptr [g_write]
        }
    }

    __declspec(naked) void bookHint()
    {
        __asm
        {
            push ebx
            call bookText
            add esp, 4
            push eax
            push 0FFAFAFAFh
            push offset kFormat
            jmp dword ptr [g_write]
        }
    }

    bool jump(uintptr_t site, const void* target)
    {
        uint8_t code[5] = {0xE9};
        const auto distance = static_cast<int32_t>(reinterpret_cast<uintptr_t>(target) - (site + 5));
        std::memcpy(code + 1, &distance, sizeof(distance));
        return Patch::write(site, code, sizeof(code));
    }

    // --- The potion of concentration's texts (ENG 0043FADC): `push "POTION_L_YELLOW_USE"; mov ecx, edi; call key; jmp`, then the
    // medium's and the small one's. Each of them charges by 120, 200 or 300 times the combo's time over 1 to 5 (00562635). ---
    uintptr_t g_large = 0, g_medium = 0, g_small = 0;
    constexpr const char* kYellow = "68 ?? ?? ?? ?? 8B CF E8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 68 ?? ?? ?? ?? 8B CF E8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 68 ?? ?? "
                                    "?? ?? 8B CF E8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 90";
    const Sig::Entry kYellowSigs[] = {
        {"concentrationLarge", kYellow, 1, Sig::Take::Match, &g_large},
        {"concentrationMedium", kYellow, 18, Sig::Take::Match, &g_medium},
        {"concentrationSmall", kYellow, 35, Sig::Take::Match, &g_small},
    };

    bool concentration()
    {
        if (Sig::resolve(kYellowSigs) != 0)
        {
            return false;
        }
        const auto key = [](uintptr_t site) { return *reinterpret_cast<const char* const*>(site); };
        return std::strcmp(key(g_large), "POTION_L_YELLOW_USE") == 0 && std::strcmp(key(g_medium), "POTION_M_YELLOW_USE") == 0 &&
            std::strcmp(key(g_small), "POTION_S_YELLOW_USE") == 0 && Patch::value(g_medium, key(g_large)) && Patch::value(g_small, key(g_large));
    }
}

void ItemNotes::install()
{
    const bool hints = Sig::resolve(kHintSigs) == 0 && jump(g_potionHint, reinterpret_cast<const void*>(&potionHint)) &&
        jump(g_bookHint, reinterpret_cast<const void*>(&bookHint));
    const bool yellow = concentration();
    LOG("Item notes: potions' times and books read {}, the potions of concentration {}", hints ? "on" : "off", yellow ? "corrected" : "as they are");
}
