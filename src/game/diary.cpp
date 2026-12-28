#include "game/diary.h"

#include "game/quest_log.h"
#include "game/script_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstddef>
#include <cstdint>
#include <iterator>

namespace
{
    // One of the diary's four books (ENG 006AFD50, made anew with the windows at every load), its chapters' pages and rows.
    struct Row
    {
        uint16_t flags;
        uint32_t title;         // 0 for the ornament over a page's first entry
        uint32_t item;
        int32_t place;          // in the quest log
        uint32_t icon;
    };
    static_assert(sizeof(Row) == 0x14);
    template <class T>
    struct Vector
    {
        T* begin;
        T* end;
        T* storage;
    };
    struct Page
    {
        uint32_t title;
        uint32_t selected;      // the row whose text is on the right
        uint8_t _08[8];
        Vector<Row> rows;
    };
    static_assert(sizeof(Page) == 0x1C);
    struct Book
    {
        uint8_t _000[0x15E];
        uint16_t chapter;
        uint8_t _160[2];
        uint16_t page;
        uint8_t _164[2];
        uint16_t kind;          // 0 the quests, 1 the hero, 2 the information, 3 the statistics
        uint8_t _168[0x97C - 0x168];
        Vector<Page> chapters[7];
    };
    static_assert(offsetof(Book, chapters) == 0x97C);

    // Fills the book (ENG 006B1990), called as it shows and as its tab is chosen; selects a chapter (ENG 006B1880).
    Sacred::Thiscall<void(Book* book)> g_build{};
    uintptr_t g_showCall = 0, g_tabCall = 0;
    Sacred::Thiscall<void(Book* book, uint32_t chapter)> g_selectChapter{};

    const Sig::Entry kSigs[] = {
        {"diaryBuildAtShow", "8B B6 A8 07 00 00 25 FF FF 00 00 8B 0C 86 E8", 14, Sig::Take::Match, &g_showCall},
        {"diaryBuildAtTab", "8B 8E A8 07 00 00 25 FF FF 00 00 8B 0C 81 E8 ?? ?? ?? ?? 8B 47 0C 8B 96", 14, Sig::Take::Match, &g_tabCall},
        {"diaryBuild", "8B B6 A8 07 00 00 25 FF FF 00 00 8B 0C 86 E8", 15, Sig::Take::Rel32, &g_build},
        {"diarySelectChapter", "53 8B 5C 24 08 56 8B F1 66 39 9E 5E 01 00 00 74 09 66 C7 86 62 01 00 00 00 00", 0, Sig::Take::Match,
            &g_selectChapter},
    };

    bool openAt(Book* book, int32_t place)
    {
        const QuestLog::Entry* quest = QuestLog::entry(place);
        if (!quest || !quest->title)
        {
            return false;
        }
        for (uint32_t c = 0; c < std::size(book->chapters); ++c)
        {
            const Vector<Page>& pages = book->chapters[c];
            for (Page* page = pages.begin; page != pages.end; ++page)
            {
                for (const Row* row = page->rows.begin; row != page->rows.end; ++row)
                {
                    if (!row->title || row->place != place)
                    {
                        continue;
                    }
                    const auto number = static_cast<uint16_t>(page - pages.begin);
                    if (book->chapter != c)
                    {
                        g_selectChapter(book, c);
                    }
                    if (number)
                    {
                        book->page = number;
                        g_selectChapter(book, c);       // again, for the arrows at the list's foot
                    }
                    page->selected = static_cast<uint32_t>(row - page->rows.begin);
                    return true;
                }
            }
        }
        return false;
    }

    void __fastcall build(Book* book, void*)
    {
        const bool first = book->kind == 0 && !book->chapters[0].begin;
        g_build(book);
        if (first)
        {
            constexpr uint32_t kEnded = 100;
            const int32_t side = QuestLog::followed(true);
            const QuestLog::Entry* quest = QuestLog::entry(side);
            if (!quest || quest->state >= kEnded || !openAt(book, side))
            {
                openAt(book, QuestLog::followed(false));
            }
        }
    }
}

void Diary::install()
{
    if (Sig::resolve(kSigs) != 0 || !ScriptState::resolve())
    {
        LOG("Diary: its code is not the expected one, it opens on its first page");
        return;
    }
    const bool on = Patch::redirectCall(g_showCall, reinterpret_cast<const void*>(&build)) &&
        Patch::redirectCall(g_tabCall, reinterpret_cast<const void*>(&build));
    LOG("Diary: it opens on the quest the hero is at {}", on ? "on" : "off");
}
