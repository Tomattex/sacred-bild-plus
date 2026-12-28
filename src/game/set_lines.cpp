#include "game/set_lines.h"

#include "game/language.h"
#include "game/own_text.h"
#include "game/ui_canvas.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sacred/ui.h"
#include "sig.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

namespace
{
    using namespace Sacred;

    struct String
    {
        wchar_t *begin, *end, *room;
    };
    // A set's bonuses (ENG 00571710, thiscall on the stats): with a text it only writes them: the name, the pieces, a line for each
    // bonus that this many pieces give. Sacred Gear knows the function by its bytes, so its call for the text is taken (005716E6).
    using BonusesFn = uint32_t(__fastcall*)(void* stats, void* edx, uint32_t set, uint32_t pieces, String* text);
    uintptr_t g_textCall = 0, g_bonusesAt = 0;
    // All the sets' bonuses, applied as the hero's values are made anew (0057AE80): with the four counts of the items whose highest damage
    // or resistance is of a kind. More than seven for the physical, more than five for another raise the resistance by 15 per cent.
    using ApplyFn = uint32_t(__fastcall*)(void* stats, void* edx, const uint8_t* counts, const void* types, String* text);
    uintptr_t g_applyCall = 0, g_applyAt = 0;
    uint8_t g_counts[4] = {};
    // The panel of the resistances (006A8A00, thiscall on the hero's window): draws the sum and the four kinds, a line each.
    uintptr_t g_panelCall = 0, g_panel = 0;
    // The equipment window asks for the tooltip with the sets that are worn (006B7F58, thiscall on the manager (x, y, text, object, flags,
    // show)), at a fixed place. The game cuts what is higher than the screen.
    uintptr_t g_tooltipCall = 0;
    Thiscall<uint32_t(cUI_Manager* self, int x, int y, const String* text, uint32_t object, uint32_t flags, uint32_t show)> g_tooltip{};
    // The sets' table: records of 70h bytes, the pieces' types first, how many at +2Ch.
    Global<const uint8_t*> g_items{};
    Global<uint32_t> g_difficulty{};
    Thiscall<uint32_t(String* text, const wchar_t* begin, const wchar_t* end, const void* allocator)> g_append{};

    constexpr const char* kText = "14 84 C0 74 10 66 0F B6 C0 55 50 57 8B CE E8 ?? ?? ?? ?? 03 D8 47 81 FF 00 01 00 00";
    constexpr const char* kApply = "52 8B CD E8 ?? ?? ?? ?? 8B 84 24 48 02 00 00 85 C0 74 12 50 8D 44 24 7C 68";
    constexpr const char* kTooltip = "6A 01 51 8D 4C 24 38 56 51 68 00 01 00 00 68 00 02 00 00 E8 ?? ?? ?? ?? 8B C8 E8";
    constexpr const char* kPanel = "50 56 68 F0 00 00 00 6A 13 51 57 53 8B CD E8 ?? ?? ?? ?? E9 ?? ?? ?? ?? 8A 85 84 0F 00 00";
    const Sig::Entry kSigs[] = {
        {"setTextCall", kText, 14, Sig::Take::Match, &g_textCall},
        {"setBonuses", kText, 15, Sig::Take::Rel32, &g_bonusesAt},
        {"setsApplyCall", kApply, 3, Sig::Take::Match, &g_applyCall},
        {"setsApply", kApply, 4, Sig::Take::Rel32, &g_applyAt},
        {"resistancePanelCall", kPanel, 14, Sig::Take::Match, &g_panelCall},
        {"resistancePanel", kPanel, 15, Sig::Take::Rel32, &g_panel},
        {"setsTooltipCall", kTooltip, 26, Sig::Take::Match, &g_tooltipCall},
        {"setsTooltip", kTooltip, 27, Sig::Take::Rel32, &g_tooltip},
        {"setsTable", "81 EC 34 08 00 00 53 55 56 57 8B 3D ?? ?? ?? ?? 8B E9 B8 93 24 49 92", 12, Sig::Take::Abs32, &g_items},
        {"setLinesDifficulty", "8B 0D ?? ?? ?? ?? 33 C0 8D 51 FF 83 FA 03 77 21 FF 24 95", 2, Sig::Take::Abs32, &g_difficulty},
        {"setLinesAppend", "8D 4C 24 27 88 44 24 27 8B 84 24 D8 00 00 00 51 52 50 8B CE E8", 21, Sig::Take::Rel32, &g_append},
    };

    uint32_t piecesOf(uint32_t set)
    {
        constexpr size_t kBegin = 0x563244, kEnd = 0x563248, kRecord = 0x70, kPieces = 0x2C;
        const uint8_t* items = *g_items;
        const uint8_t *begin = nullptr, *end = nullptr;
        if (items)
        {
            std::memcpy(&begin, items + kBegin, sizeof(begin));
            std::memcpy(&end, items + kEnd, sizeof(end));
        }
        return begin && begin + kRecord * (set + 1) <= end ? begin[kRecord * set + kPieces] : 0;
    }

    void append(String* text, const std::wstring& what)
    {
        const char allocator = 0;
        g_append(text, what.data(), what.data() + what.size(), &allocator);
    }

    // Where the text of each set begins in the text of them all.
    std::vector<size_t> g_starts;

    std::vector<std::wstring> linesOf(const wchar_t* begin, const wchar_t* end)
    {
        std::vector<std::wstring> lines;
        std::wstring line;
        for (const wchar_t* p = begin; p < end; ++p)
        {
            constexpr size_t kColour = 10;      // \cAARRGGBB
            if (p[0] == L'\\' && end - p >= static_cast<ptrdiff_t>(kColour) && p[1] == L'c')
            {
                p += kColour - 1;
            }
            else if (*p == L'\n')
            {
                lines.push_back(std::move(line));
                line.clear();
            }
            else if (*p)
            {
                line += *p;
            }
        }
        lines.push_back(std::move(line));
        std::erase_if(lines, [](const std::wstring& l) { return l.find_first_not_of(L" :") == std::wstring::npos; });
        return lines;
    }

    constexpr const wchar_t* kGray = L"\\cFFA0A0A0";

    // The tooltip breaks long lines itself and forgets the colour then: broken here, each part with its own.
    std::wstring inGray(std::wstring line)
    {
        constexpr size_t kLongest = 38;
        std::wstring all;
        while (line.size() > kLongest)
        {
            size_t space = line.rfind(L' ', kLongest);
            if (space == std::wstring::npos || space == 0)
            {
                space = line.find(L' ', kLongest);
            }
            if (space == std::wstring::npos)
            {
                break;
            }
            all += kGray + line.substr(0, space) + L"\n";
            line.erase(0, space + 1);
        }
        return all + kGray + line + L"\n";
    }

    // What a set does with so many pieces that the game has no line for.
    std::vector<std::wstring> untold(uint32_t set, uint32_t pieces)
    {
        if (set == 22 && pieces == 5)
        {
            return {OwnText::get(OwnText::Id::setPotions)};
        }
        if (set == 23 && pieces == 6)
        {
            return {OwnText::get(OwnText::Id::setFire)};
        }
        if (set == 58 && pieces == 6)
        {
            return {OwnText::get(OwnText::Id::setFlight)};
        }
        if (set == 6 && pieces == 9)
        {
            constexpr float kFactors[] = {1.0f, 1.34f, 1.67f, 2.0f, 2.34f};
            const uint32_t difficulty = *g_difficulty;
            const int more = static_cast<int>(2.0f * (difficulty < std::size(kFactors) ? kFactors[difficulty] : 1.0f));
            std::vector<std::wstring> lines;
            for (const char* art : {"798", "814", "806", "818", "8215"})
            {
                lines.push_back(Language::text(art) + L": +" + std::to_wstring(more));
            }
            return lines;
        }
        return {};
    }

    uint32_t __fastcall setText(void* stats, void*, uint32_t set, uint32_t worn, String* text)
    {
        const auto bonuses = reinterpret_cast<BonusesFn>(g_bonusesAt);
        constexpr uint32_t kMostPieces = 11;
        const uint32_t pieces = std::min(piecesOf(set & 0xFFFF), kMostPieces);
        worn &= 0xFFFF;
        const size_t before = static_cast<size_t>(text->end - text->begin);
        if (before == 0)
        {
            g_starts.clear();
        }
        g_starts.push_back(before);
        // The lines that each count adds, written by the game itself and taken out again.
        std::vector<std::wstring> seen;
        std::wstring more;
        for (uint32_t n = worn; n <= pieces; ++n)
        {
            bonuses(stats, nullptr, set, n, text);
            std::vector<std::wstring> lines = linesOf(text->begin + before, text->end);
            text->end = text->begin + before;
            *text->end = 0;
            if (n == worn)
            {
                seen = std::move(lines);
                continue;
            }
            std::wstring added;
            const auto add = [&](const std::wstring& line) { added += (added.empty() ? L"" : L", ") + line; };
            for (const std::wstring& line : lines)
            {
                if (std::find(seen.begin(), seen.end(), line) == seen.end())
                {
                    add(line);
                    seen.push_back(line);
                }
            }
            for (const std::wstring& line : untold(set, n))
            {
                add(line);
            }
            if (!added.empty())
            {
                std::vector<wchar_t> buffer(added.size() + 64);
                std::swprintf(buffer.data(), buffer.size(), OwnText::get(OwnText::Id::setWithPieces), static_cast<int>(n), added.c_str());
                more += inGray(buffer.data());
            }
        }
        const uint32_t answer = bonuses(stats, nullptr, set, worn, text);
        std::wstring all;
        for (uint32_t n = 1; n <= worn; ++n)
        {
            for (const std::wstring& line : untold(set, n))
            {
                all += line + L"\n";
            }
        }
        all += more;
        if (!all.empty())
        {
            if (text->end > text->begin && text->end[-1] != L'\n')
            {
                all.insert(0, L"\n");
            }
            append(text, all);
        }
        return answer;
    }

    // --- More sets than the screen is high: beside each other. ---

    constexpr int kEdge = 16, kWidth = 1024, kHeight = 768, kMostHigh = kHeight - 3 * kEdge, kMostWide = kWidth - 3 * kEdge, kGap = 6;
    struct Column
    {
        std::wstring text;
        int width = 0, height = 0;
    };
    // What the last request was split into, and where it goes; drawn with the popups.
    struct Columns
    {
        std::wstring all;               // the text that they were made of
        std::vector<Column> parts;
        UiCanvas::Frame frame;
        uint32_t flags = 0;
        bool asked = false;
    } g_columns;

    cUI_Popup* tooltipOf(cUI_Manager* manager)
    {
        constexpr size_t kIndex = 0x54;
        uint16_t index;
        std::memcpy(&index, reinterpret_cast<const uint8_t*>(manager) + kIndex, sizeof(index));
        return index < manager->popups.size() ? manager->popups[index] : nullptr;
    }

    void ask(cUI_Manager* manager, int x, int y, const std::wstring& text, uint32_t flags)
    {
        const String string{const_cast<wchar_t*>(text.data()), const_cast<wchar_t*>(text.data() + text.size()),
            const_cast<wchar_t*>(text.data() + text.size() + 1)};
        g_tooltip(manager, x, y, &string, 0, flags, 1);
    }

    Column measured(cUI_Manager* manager, cUI_Popup* popup, std::wstring text, uint32_t flags)
    {
        ask(manager, kEdge, kEdge, text, flags);
        popup->layout();
        return {std::move(text), popup->width, popup->height};
    }

    // The sets' texts without the blank lines around them.
    std::vector<std::wstring> setsOf(const std::wstring& all)
    {
        std::vector<std::wstring> sets;
        for (size_t i = 0; i < g_starts.size(); ++i)
        {
            const size_t end = i + 1 < g_starts.size() ? g_starts[i + 1] : all.size();
            if (g_starts[i] >= end || end > all.size())
            {
                return {};
            }
            std::wstring one = all.substr(g_starts[i], end - g_starts[i]);
            while (!one.empty() && (one.back() == L'\n' || one.back() == 0))
            {
                one.pop_back();
            }
            one.erase(0, one.find_first_not_of(L'\n'));
            if (!one.empty())
            {
                sets.push_back(std::move(one));
            }
        }
        return sets;
    }

    // The sets in their order in the fewest columns that are high enough, the highest as low as it can be; empty if they don't fit.
    std::vector<std::wstring> arranged(const std::vector<std::wstring>& sets, const std::vector<int>& heights, size_t most)
    {
        const auto fill = [&](int limit)
        {
            std::vector<std::wstring> columns;
            int high = 0;
            for (size_t i = 0; i < sets.size(); ++i)
            {
                if (columns.empty() || high + heights[i] > limit)
                {
                    columns.push_back(sets[i]);
                    high = heights[i];
                }
                else
                {
                    columns.back() += L"\n\n" + sets[i];
                    high += heights[i];
                }
            }
            return columns;
        };
        if (*std::max_element(heights.begin(), heights.end()) > kMostHigh)
        {
            return {};
        }
        std::vector<std::wstring> best = fill(kMostHigh);
        if (best.size() > most)
        {
            return {};
        }
        const size_t count = best.size();
        for (int limit = kMostHigh - 8; limit >= *std::max_element(heights.begin(), heights.end()); limit -= 8)
        {
            std::vector<std::wstring> lower = fill(limit);
            if (lower.size() > count)
            {
                break;
            }
            best = std::move(lower);
        }
        return best;
    }

    // Without what more pieces would give.
    std::wstring withoutGray(const std::wstring& set)
    {
        std::wstring kept;
        for (size_t at = 0; at < set.size();)
        {
            const size_t end = std::min(set.find(L'\n', at), set.size());
            if (set.compare(at, std::wcslen(kGray), kGray) != 0)
            {
                kept += set.substr(at, end - at) + L"\n";
            }
            at = end + 1;
        }
        while (!kept.empty() && kept.back() == L'\n')
        {
            kept.pop_back();
        }
        return kept;
    }

    std::vector<Column> split(cUI_Manager* manager, cUI_Popup* popup, const std::wstring& all, uint32_t flags)
    {
        std::vector<std::wstring> sets = setsOf(all);
        if (sets.size() < 2 || measured(manager, popup, all, flags).height <= kMostHigh)
        {
            return {};
        }
        std::vector<int> heights;
        int widest = 1, line = 0;
        const auto measure = [&](const std::wstring& set)
        {
            const Column one = measured(manager, popup, set, flags);
            widest = std::max(widest, one.width);
            return one.height + line;           // with the blank line over the next one
        };
        line = measured(manager, popup, L"A\nA", flags).height - measured(manager, popup, L"A", flags).height;
        for (const std::wstring& set : sets)
        {
            heights.push_back(measure(set));
        }
        const size_t most = std::max(1, (kMostWide + kGap) / (widest + kGap));
        std::vector<std::wstring> texts = arranged(sets, heights, most);
        // Still too many: from the last set on without what more pieces give.
        for (size_t i = sets.size(); texts.empty() && i-- > 0;)
        {
            sets[i] = withoutGray(sets[i]);
            heights[i] = measure(sets[i]);
            texts = arranged(sets, heights, most);
        }
        std::vector<Column> columns;
        for (std::wstring& text : texts)
        {
            columns.push_back(measured(manager, popup, std::move(text), flags));
        }
        // All as high as the highest.
        const auto highest = std::max_element(columns.begin(), columns.end(), [](const Column& a, const Column& b) { return a.height < b.height; });
        const int height = highest != columns.end() ? highest->height : 0;
        for (Column& column : columns)
        {
            if (const int missing = line > 0 ? (height - column.height) / line : 0; missing > 0)
            {
                column = measured(manager, popup, column.text + std::wstring(static_cast<size_t>(missing), L'\n'), flags);
            }
        }
        return columns;
    }

    uint32_t __fastcall askTooltip(cUI_Manager* manager, void*, int x, int y, const String* text, uint32_t object, uint32_t flags, uint32_t show)
    {
        cUI_Popup* popup = text && show ? tooltipOf(manager) : nullptr;
        if (!popup)
        {
            return g_tooltip(manager, x, y, text, object, flags, show);
        }
        std::wstring all(text->begin, text->end);
        if (all != g_columns.all)
        {
            g_columns.parts = split(manager, popup, all, flags);
            g_columns.all = std::move(all);
        }
        g_columns.asked = !g_columns.parts.empty();
        g_columns.flags = flags;
        g_columns.frame = UiCanvas::frame();
        return g_tooltip(manager, x, y, text, object, flags, show);
    }

    uint32_t __fastcall applySets(void* stats, void*, const uint8_t* counts, const void* types, String* text)
    {
        cObjectManager* objects = cObjectManager::instance();
        const cCreature* hero = objects ? objects->hero() : nullptr;
        if (hero && counts && stats == reinterpret_cast<const uint8_t*>(hero) + 0x3A8)
        {
            std::memcpy(g_counts, counts, sizeof(g_counts));
        }
        return reinterpret_cast<ApplyFn>(g_applyAt)(stats, nullptr, counts, types, text);
    }

    // After the panel: the counts between the kinds' names and their numbers, in the small font of the window's frame.
    void __cdecl counts(void* clip, int x, int y, int row, int width, void* font, uint32_t colour)
    {
        struct Rect
        {
            int x, y;
            int16_t width, height;
        };
        // A font's text (the method at +18h of its table, thiscall (clip, place, text, colour, flags)).
        using DrawFn = uint32_t(__fastcall*)(void* font, void* edx, void* clip, const Rect* at, const wchar_t* text, uint32_t colour, uint32_t flags);
        constexpr uint32_t kRight = 4;
        constexpr int kNumber = 42;             // what the number at the right end needs
        if (!font)
        {
            return;
        }
        const auto draw = reinterpret_cast<DrawFn>((*static_cast<const uintptr_t**>(font))[0x18 / 4]);
        for (int i = 0; i < 4; ++i)
        {
            const int need = i == 0 ? 8 : 6, have = g_counts[i];
            if (!have)
            {
                continue;
            }
            wchar_t text[96];
            if (have >= need)
            {
                std::swprintf(text, std::size(text), OwnText::get(OwnText::Id::elementGiven), have);
            }
            else
            {
                std::swprintf(text, std::size(text), OwnText::get(OwnText::Id::elementCount), have, need);
            }
            const Rect at = {x, y + row * (i + 1) + 3, static_cast<int16_t>((width & 0xFFFF) - kNumber), 16};
            draw(font, nullptr, clip, &at, text, colour, kRight);
        }
    }

    // The panel takes seven values; the frame's small font is at [esp + 50h] before them, the window (its colour at +14h) in ebp.
    __declspec(naked) void panelStub()
    {
        __asm
        {
            push dword ptr [esp + 1Ch]
            push dword ptr [esp + 1Ch]
            push dword ptr [esp + 1Ch]
            push dword ptr [esp + 1Ch]
            push dword ptr [esp + 1Ch]
            push dword ptr [esp + 1Ch]
            push dword ptr [esp + 1Ch]
            call g_panel
            push dword ptr [ebp + 14h]
            push dword ptr [esp + 4 + 20h + 50h]
            push dword ptr [esp + 8 + 14h]
            push dword ptr [esp + 0Ch + 10h]
            push dword ptr [esp + 10h + 0Ch]
            push dword ptr [esp + 14h + 8]
            push dword ptr [esp + 18h + 4]
            call counts
            add esp, 1Ch
            ret 1Ch
        }
    }
}

void SetLines::drawColumns(cUI_Manager* manager, IDirect3DDevice7* device)
{
    if (!g_columns.asked)
    {
        return;
    }
    g_columns.asked = false;
    cUI_Popup* popup = manager ? tooltipOf(manager) : nullptr;
    if (!popup || !popup->visible())
    {
        return;
    }
    // Something else may have asked for the tooltip since: the last one is what the game shows.
    constexpr size_t kPopupText = 0x115C;
    String now;
    std::memcpy(&now, reinterpret_cast<const uint8_t*>(popup) + kPopupText, sizeof(now));
    if (!now.begin || std::wstring_view(now.begin, now.end) != g_columns.all)
    {
        return;
    }
    int width = -kGap, height = 0;
    for (const Column& column : g_columns.parts)
    {
        width += column.width + kGap;
        height = std::max(height, column.height);
    }
    constexpr int kLeft = 512, kTop = 256;      // the game's place for it
    int x = std::max(std::min(kLeft, kWidth - 2 * kEdge - width), kEdge);
    const int y = std::max(std::min(kTop, kHeight - 2 * kEdge - height), kEdge);
    const UiCanvas::FrameScope scope{g_columns.frame};
    for (const Column& column : g_columns.parts)
    {
        ask(manager, x, y, column.text, g_columns.flags);
        popup->vtable->render(popup, nullptr, device);
        x += column.width + kGap;
    }
    popup->clearFlags(cUI_Control2::visibleFlag);       // the game draws no more of it
}

void SetLines::install()
{
    const bool ok = Sig::resolve(kSigs) == 0;
    const bool sets = ok && Patch::redirectCall(g_textCall, reinterpret_cast<const void*>(&setText));
    const bool kinds = ok && Patch::redirectCall(g_applyCall, reinterpret_cast<const void*>(&applySets)) &&
        Patch::redirectCall(g_panelCall, reinterpret_cast<const void*>(&panelStub));
    const bool columns = sets && Patch::redirectCall(g_tooltipCall, reinterpret_cast<const void*>(&askTooltip));
    LOG("Set lines: more pieces {}, many sets beside each other {}, items by kind {}", sets ? "on" : "off", columns ? "on" : "off",
        kinds ? "on" : "off");
}
