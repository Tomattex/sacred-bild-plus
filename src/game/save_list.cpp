#include "game/save_list.h"

#include "game/cave_ways.h"
#include "game/language.h"
#include "game/own_text.h"
#include "game/save_check.h"
#include "game/save_hero.h"
#include "game/save_picture.h"
#include "game/ui_draw.h"
#include "game/ui_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sacred/object.h"
#include "sacred/ui.h"
#include "sig.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <string>
#include <vector>

struct IDirect3DDevice7;

namespace
{
    using namespace Sacred;

    // The saves' window (cUI_Savegame): the quicksave's entry at +168h, the others' vector at +15Ch, 310h bytes each: the picture, the
    // file's name at +4, the date's text at +104h, the save's name at +204h. The chosen row at +156h (0 the quicksave, 1 to 3 the list's
    // from the first one shown on), its save's number at +158h, what the window is for at +75Ch.
    constexpr size_t kRow = 0x156, kNumber = 0x158, kList = 0x15C, kQuick = 0x168, kEntry = 0x310, kFile = 4, kDate = 0x104, kName = 0x204, kMode = 0x75C;
    constexpr size_t kLoadButton = 0x764, kSaveButton = 0x820, kDeleteButton = 0x8DC;
    constexpr uint16_t kNoRow = 0x7FFF;             // no such entry: the window's commands take it for an empty one
    // What the header of a save holds (its first 256 bytes): the hero's class, 2 for the campaign of Ancaria and 3 for Underworld's, the
    // time it was saved, the difficulty.
    constexpr size_t kHeader = 0x100, kClass = 0x14, kCampaign = 0x24, kTime = 0x5C, kTimeSize = 0x20, kDifficulty = 0x84;
    constexpr uint32_t kUnderworld = 3;

    // A row's drawing (ENG 0071E293): `lea edx, [esi + 4]; lea ecx, [the field]; push edx; call set text (narrow)`, the date's after it
    // with the wide one.
    uintptr_t g_fileCall = 0;
    Thiscall<uint32_t(void* field, const char* text)> g_setNarrow{};
    Thiscall<uint32_t(void* field, const wchar_t* text)> g_setWide{};
    // After the list has moved (0071DC5E): choose the row again (0071C360, thiscall (row)); the first entry shown (0071C2B0, thiscall).
    uintptr_t g_againCall = 0;
    Thiscall<uint32_t(cUI_Window2* window, uint32_t row)> g_choose{};
    Thiscall<uint16_t(const cUI_Window2* window)> g_first{};
    // A question's text, as the message box draws it (00721C86, thiscall on the texts (id) -> its string).
    struct String
    {
        const wchar_t *begin, *end, *room;
    };
    uintptr_t g_questionCall = 0;
    Thiscall<const String*(void* texts, uint32_t id)> g_text{};
    // "Load game?" (0071D2CD), and the command that loads (0071CE01), which its OK gives.
    uintptr_t g_askLoad = 0, g_askLoadGo = 0, g_load = 0;
    uint32_t g_askLoadText = 0;
    // Before it (0071CDF8): `cmp si, bx; jne "Load game?"; mov edi, 6`, si whether the chosen row holds a save. The box that says that a save
    // is of another version (0071D210) says as well that it is damaged.
    uintptr_t g_loadRow = 0, g_refuse = 0;
    bool g_damaged = false;
    uintptr_t g_frameCall = 0, g_show = 0;
    Thiscall<uint32_t(cUI_Window2* window, IDirect3DDevice7* device, uint32_t row)> g_drawFrame{};
    using ShowFn = uint32_t(__fastcall*)(cUI_Window2* window, void* edx, uint32_t open);
    ShowFn g_origShow = nullptr;
    uintptr_t g_quickRowCall = 0, g_rowCall = 0;
    Thiscall<uint32_t(cUI_Window2* window, IDirect3DDevice7* device, uint32_t row)> g_drawRow{};
    // The text's name of a region of the world (004254A0, cdecl (area)), as overview_map.cpp's.
    Cdecl<const char*(uint32_t area)> g_regionName{};

    constexpr const char* kFileCall = "8D 56 04 8D 8B 44 0F 00 00 52 E8 ?? ?? ?? ?? 81 C6 04 01 00 00 8D 8B 34 14 00 00 56 E8";
    constexpr const char* kRow0 = "6A 00 55 8B CE E8 ?? ?? ?? ?? 8B CB E8";
    constexpr const char* kFrame = "66 8B 86 56 01 00 00 8B CE 50 55 E8 ?? ?? ?? ?? 5F 5B";
    constexpr const char* kAgain = "66 8B 86 56 01 00 00 8B CE 50 E8";
    constexpr const char* kQuestion = "8B 96 64 01 00 00 8B CF 52 E8 ?? ?? ?? ?? 8B E8 33 C0 8D 4C 24 30";
    constexpr const char* kAskLoad = "68 ?? ?? ?? ?? E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 8B F8 C7 44 24 14 ?? ?? ?? ?? 68 ?? ?? ?? ?? 68 ?? ?? ?? ?? 8D 4C 24 "
                                     "44 C7 84 24 6C 03 00 00 0C 00 00 00";
    const Sig::Entry kSigs[] = {
        {"saveFileCall", kFileCall, 10, Sig::Take::Match, &g_fileCall},
        {"saveSetNarrow", kFileCall, 11, Sig::Take::Rel32, &g_setNarrow},
        {"saveSetWide", kFileCall, 29, Sig::Take::Rel32, &g_setWide},
        {"saveQuickRowCall", kRow0, 5, Sig::Take::Match, &g_quickRowCall},
        {"saveDrawRow", kRow0, 6, Sig::Take::Rel32, &g_drawRow},
        {"saveRowCall", "8B D7 8B CE 2B D3 42 52 55 E8 ?? ?? ?? ?? 8B 44 24 14 47 3B F8", 9, Sig::Take::Match, &g_rowCall},
        {"saveFrameCall", kFrame, 11, Sig::Take::Match, &g_frameCall},
        {"saveFrame", kFrame, 12, Sig::Take::Rel32, &g_drawFrame},
        {"saveShow", "53 8B 5C 24 08 55 8B E9 53 E8 ?? ?? ?? ?? A1 ?? ?? ?? ?? 84 DB 74 72 85 C0 74 10 E8 ?? ?? ?? ?? 8B C8 E8 ?? ?? ?? ?? 84 C0 74 19 6A 04", 0,
            Sig::Take::Match, &g_show},
        {"saveAgainCall", kAgain, 10, Sig::Take::Match, &g_againCall},
        {"saveChoose", kAgain, 11, Sig::Take::Rel32, &g_choose},
        {"saveFirst", "53 56 8B F1 57 8D BE 78 04 00 00 8B CF E8 ?? ?? ?? ?? 8B D8 8B 86 5C 07 00 00", 0, Sig::Take::Match, &g_first},
        {"saveQuestionCall", kQuestion, 9, Sig::Take::Match, &g_questionCall},
        {"saveQuestion", kQuestion, 10, Sig::Take::Rel32, &g_text},
        {"saveAskLoad", kAskLoad, 0, Sig::Take::Match, &g_askLoad},
        {"saveLoad", "BF 06 00 00 00 E9 ?? ?? ?? ??", 0, Sig::Take::Match, &g_load},
        {"saveLoadRow", "66 3B F3 0F 85 ?? ?? ?? ?? BF 06 00 00 00 E9", 0, Sig::Take::Match, &g_loadRow},
        {"saveRefuse", "83 BD 74 04 00 00 1B 0F 87 ?? ?? ?? ?? 66 3B F3", 9, Sig::Take::Rel32, &g_refuse},
        {"saveRegionName", "50 E8 ?? ?? ?? ?? 83 C4 04 3B C3 89 44 24 18", 2, Sig::Take::Rel32, &g_regionName},
    };

    template <class T>
    T at(const void* base, size_t offset)
    {
        T value;
        std::memcpy(&value, static_cast<const uint8_t*>(base) + offset, sizeof(value));
        return value;
    }

    // --- What a save is of. ---

    constexpr const char* kMagic = "SacredBild save 1";

    bool readFile(const std::string& path, void* data, size_t size, size_t& read)
    {
        FILE* file = std::fopen(path.c_str(), "rb");
        if (!file)
        {
            return false;
        }
        read = std::fread(data, 1, size, file);
        std::fclose(file);
        return true;
    }

    // "SAVE\GAME07.PAK" -> "SAVE\GAME07.info", or .jpg.
    std::string beside(std::string path, const char* extension = ".info")
    {
        const size_t dot = path.rfind('.');
        return dot == std::string::npos ? std::string() : path.substr(0, dot) + extension;
    }

    // The time of a save as its file's header has it: it ties the file beside it to it.
    std::string stampOf(const uint8_t* header)
    {
        std::string stamp;
        for (size_t i = 0; i < kTimeSize; i += sizeof(uint32_t))
        {
            stamp += std::to_string(at<uint32_t>(header, kTime + i)) + (i + sizeof(uint32_t) < kTimeSize ? "." : "");
        }
        return stamp;
    }

    // `ours`: whether what lies beside it is of this save.
    std::wstring describe(const std::string& file, bool& ours)
    {
        ours = false;
        const std::string path = ".\\SAVE\\" + file;
        uint8_t header[kHeader] = {};
        size_t read = 0;
        if (!readFile(path, header, sizeof(header), read) || read != sizeof(header))
        {
            return {};
        }
        std::vector<std::wstring> parts;
        const auto add = [&](std::wstring part)
        {
            if (!part.empty())
            {
                parts.push_back(std::move(part));
            }
        };
        const uint32_t heroClass = at<uint32_t>(header, kClass);
        if (heroClass == 0 || heroClass >= cCreature::heroClasses)
        {
            return {};
        }
        constexpr uint32_t kClassNames = 48;            // the texts 49 to 57: Seraphim, Gladiator, ...
        add(Language::text(kClassNames + heroClass));
        // The lines beside it: the magic, the stamp, the level, the region's name.
        char text[256] = {};
        size_t length = 0;
        std::wstring region;
        if (readFile(beside(path), text, sizeof(text) - 1, length))
        {
            char stamp[128] = {}, name[64] = {};
            int level = 0;
            const std::string format = std::string(kMagic) + "\n%127s %d %63s";
            if (std::sscanf(text, format.c_str(), stamp, &level, name) >= 2 && stampOf(header) == stamp && level > 0)
            {
                ours = true;
                add(Language::text("1070") + L" " + std::to_wstring(level));
                region = *name ? Language::text(name) : std::wstring();
            }
        }
        constexpr const char* kDifficulties[] = {"UI_DIFFICULTY_BRONZE", "UI_DIFFICULTY_SILVER", "UI_DIFFICULTY_GOLD", "UI_DIFFICULTY_PLATINUM",
            "UI_DIFFICULTY_NIOB"};
        if (const uint32_t difficulty = at<uint32_t>(header, kDifficulty); difficulty < std::size(kDifficulties))
        {
            add(Language::text(kDifficulties[difficulty]));
        }
        add(!region.empty() ? region : Language::text(at<uint32_t>(header, kCampaign) == kUnderworld ? "UI_MAINMENU_CAMPAIGN_ADDON" : "UI_MAINMENU_CAMPAIGN_SACRED"));
        std::wstring all;
        for (const std::wstring& part : parts)
        {
            all += (all.empty() ? L"" : L", ") + part;
        }
        return all;
    }

    struct Known
    {
        std::wstring text;
        bool ours = false;
        FILETIME written{};
        ULONGLONG looked = 0;
    };

    // Read again once the file is another.
    const Known& described(const std::string& file)
    {
        constexpr ULONGLONG kRest = 1000;
        static std::map<std::string, Known> s_known;
        Known& known = s_known[file];
        const ULONGLONG now = GetTickCount64();
        if (known.looked && now - known.looked < kRest)
        {
            return known;
        }
        WIN32_FILE_ATTRIBUTE_DATA data{};
        GetFileAttributesExA((".\\SAVE\\" + file).c_str(), GetFileExInfoStandard, &data);
        if (!known.looked || CompareFileTime(&data.ftLastWriteTime, &known.written) != 0)
        {
            known.written = data.ftLastWriteTime;
            known.text = describe(file, known.ours);
        }
        known.looked = now;
        return known;
    }

    cUI_Window2* window()
    {
        cUI_Window2* open = UiState::shown(cUI_Manager::Window::savegame) ? UiState::window(cUI_Manager::Window::savegame) : nullptr;
        return open ? open : UiState::menu(cUI_Manager::savegameMenu);
    }

    int g_shownFirst = 0;       // the first entry shown before the list moved

    uint32_t __fastcall setFile(void* field, void*, const char* file)
    {
        if (const cUI_Window2* saves = window())
        {
            g_shownFirst = g_first(saves);
        }
        const std::wstring& text = described(file).text;
        return text.empty() ? g_setNarrow(field, file) : g_setWide(field, text.c_str());
    }

    // --- The one chosen. ---

    int g_chosen = -1;          // the list's entry that is chosen while it is out of view

    uint32_t __fastcall chooseAgain(cUI_Window2* saves, void*, uint32_t row)
    {
        const int first = g_first(saves);
        row &= 0xFFFF;
        const int before = std::exchange(g_shownFirst, first);
        if (row == 0)
        {
            return g_choose(saves, row);
        }
        const int chosen = row == kNoRow ? g_chosen : before + static_cast<int>(row) - 1;
        constexpr int kRows = 3;
        constexpr uint32_t kSaving = 1;
        auto* bytes = reinterpret_cast<uint8_t*>(saves);
        const auto button = [&](size_t offset) { return reinterpret_cast<cUI_Control2*>(bytes + offset); };
        const bool saving = at<uint32_t>(bytes, kMode) == kSaving;
        if (chosen >= first && chosen < first + kRows)
        {
            g_chosen = -1;
            if (saving)
            {
                button(kSaveButton)->setFlags(cUI_Control2::enabledFlag);
            }
            return g_choose(saves, static_cast<uint32_t>(chosen - first + 1));
        }
        // Out of view: none, without its buttons, until it comes back or another is clicked.
        g_chosen = chosen;
        const uint16_t none = kNoRow, number = 0;
        std::memcpy(bytes + kRow, &none, sizeof(none));
        std::memcpy(bytes + kNumber, &number, sizeof(number));
        for (const size_t offset : {kLoadButton, kSaveButton, kDeleteButton})
        {
            button(offset)->clearFlags(cUI_Control2::enabledFlag);
        }
        return 0;
    }

    // The chosen save's entry, nullptr if there is none.
    const uint8_t* chosenEntry(const cUI_Window2* saves)
    {
        const auto* bytes = reinterpret_cast<const uint8_t*>(saves);
        const uint16_t row = at<uint16_t>(bytes, kRow);
        if (row == 0)
        {
            return bytes + kQuick;
        }
        const auto begin = at<uintptr_t>(bytes, kList), end = at<uintptr_t>(bytes, kList + 4);
        const uintptr_t entry = begin + (static_cast<size_t>(g_first(saves)) + row - 1) * kEntry;
        return begin && entry + kEntry <= end ? reinterpret_cast<const uint8_t*>(entry) : nullptr;
    }

    // --- The pictures. ---

    // A row's drawing (0071DFA0, thiscall (device, row)): ours over the picture, whose places are at +6FCh, 0Ch bytes a row.
    uint32_t __fastcall drawRow(cUI_Window2* saves, void*, IDirect3DDevice7* device, uint32_t row)
    {
        const uint32_t result = g_drawRow(saves, device, row);
        const auto* bytes = reinterpret_cast<const uint8_t*>(saves);
        const uint32_t which = row & 0xFFFF;
        constexpr size_t kPlaces = 0x6FC, kPlace = 0x0C;
        constexpr uint32_t kRows = 4;
        const auto begin = at<uintptr_t>(bytes, kList), end = at<uintptr_t>(bytes, kList + 4);
        const uintptr_t listed = begin + (static_cast<size_t>(g_first(saves)) + which - 1) * kEntry;
        const uint8_t* entry = which == 0 ? bytes + kQuick : which < kRows && begin && listed + kEntry <= end ? reinterpret_cast<const uint8_t*>(listed) : nullptr;
        if (!entry || !entry[kFile])
        {
            return result;
        }
        const std::string file(reinterpret_cast<const char*>(entry + kFile), strnlen(reinterpret_cast<const char*>(entry + kFile), 0x40));
        if (described(file).ours)
        {
            const UiRect place = at<UiRect>(bytes, kPlaces + which * kPlace);
            SavePicture::draw(device, beside(".\\SAVE\\" + file, ".jpg"), static_cast<float>(place.x), static_cast<float>(place.y),
                static_cast<float>(place.x + place.width), static_cast<float>(place.y + place.height));
        }
        return result;
    }

    // The frame about the chosen row, the last that the window draws (0071DCE0, thiscall (device, row)): the save's hero after it.
    uint32_t __fastcall drawChosen(cUI_Window2* saves, void*, IDirect3DDevice7* device, uint32_t row)
    {
        const uint32_t result = g_drawFrame(saves, device, row);
        const uint8_t* entry = chosenEntry(saves);
        const auto* name = entry ? reinterpret_cast<const char*>(entry + kFile) : nullptr;
        SaveHero::draw(device, name && *name ? ".\\SAVE\\" + std::string(name, strnlen(name, 0x40)) : std::string());
        return result;
    }

    // The window opens or closes (0071D720, thiscall (whether)).
    uint32_t __fastcall show(cUI_Window2* saves, void* edx, uint32_t open)
    {
        if (!(open & 0xFF))
        {
            SaveHero::drop();
        }
        return g_origShow(saves, edx, open);
    }

    // --- The questions. ---

    const String* __fastcall question(void* texts, void*, uint32_t id)
    {
        const String* text = g_text(texts, id);
        const cUI_Window2* saves = text && text->begin ? window() : nullptr;
        const uint8_t* entry = saves ? chosenEntry(saves) : nullptr;
        if (!entry || !entry[kFile])
        {
            return text;
        }
        std::wstring asked(text->begin, text->end);
        bool ours = false;
        for (const char* key : {"UI_BUSY_SAVE_OVERWRITE", "UI_BUSY_SAVE_ERASE", "UI_BUSY_LOAD_SURE", "UI_BUSY_SAVEGAME_VER"})
        {
            const std::wstring one = Language::text(key);
            ours = ours || (!one.empty() && asked.starts_with(one));
        }
        if (!ours)
        {
            return text;
        }
        if (g_damaged && asked.starts_with(Language::text("UI_BUSY_SAVEGAME_VER")))
        {
            asked = OwnText::get(OwnText::Id::saveDamaged);
        }
        static std::wstring s_text;
        static String s_string;
        const std::string name(reinterpret_cast<const char*>(entry + kName), strnlen(reinterpret_cast<const char*>(entry + kName), 0x100));
        wchar_t wide[0x100] = {};
        MultiByteToWideChar(CP_ACP, 0, name.c_str(), -1, wide, static_cast<int>(std::size(wide)));
        const auto* date = reinterpret_cast<const wchar_t*>(entry + kDate);
        const std::wstring which = (*wide ? std::wstring(wide) + L", " : std::wstring()) + std::wstring(date, wcsnlen(date, 0x80));
        // The box centers the lines together: the question over the middle of the name.
        constexpr uint16_t kFont = 1;
        const int space = std::max(1, UiDraw::textWidth(kFont, L"\u00A0")), apart = UiDraw::textWidth(kFont, which.c_str()) - UiDraw::textWidth(kFont, asked.c_str());
        s_text = std::wstring(static_cast<size_t>(std::max(0, apart / 2 / space)), L'\u00A0') + asked + L"\n" + which;
        s_string = {s_text.data(), s_text.data() + s_text.size(), s_text.data() + s_text.size() + 1};
        return &s_string;
    }

    // The save of the chosen row can't be loaded.
    uint32_t __cdecl damagedRow(const cUI_Window2* saves)
    {
        const uint8_t* entry = chosenEntry(saves);
        g_damaged = entry && entry[kFile] &&
            SaveCheck::damaged(".\\SAVE\\" + std::string(reinterpret_cast<const char*>(entry + kFile), strnlen(reinterpret_cast<const char*>(entry + kFile), 0x40)));
        return g_damaged ? 1 : 0;
    }

    // si and bx as above, ebp the window.
    __declspec(naked) void loadRowStub()
    {
        __asm
        {
            cmp si, bx
            je empty
            pushad
            push ebp
            call damagedRow
            add esp, 4
            test eax, eax
            popad
            jne refuse
            jmp dword ptr [g_askLoad]
        refuse:
            jmp dword ptr [g_refuse]
        empty:
            jmp dword ptr [g_load]
        }
    }

    // edi the command, ebp the window.
    __declspec(naked) void askLoadStub()
    {
        __asm
        {
            cmp dword ptr [ebp + 75Ch], 2       // opened from the main menu
            je load
            push g_askLoadText
            jmp dword ptr [g_askLoadGo]
        load:
            jmp dword ptr [g_load]
        }
    }
}

void SaveList::saved(const char* path)
{
    cObjectManager* objects = cObjectManager::instance();
    const cCreature* hero = objects ? objects->hero() : nullptr;
    uint8_t header[kHeader] = {};
    size_t read = 0;
    if (!hero || !g_regionName || !readFile(path, header, sizeof(header), read) || read != sizeof(header))
    {
        return;
    }
    constexpr float kUnitsPerCell = 53.66563f;
    constexpr uint32_t kAreas = 69;
    const uint8_t* sector = CaveWays::sectorAt(static_cast<int>(hero->x / kUnitsPerCell), static_cast<int>(hero->y / kUnitsPerCell));
    const uint8_t* info = sector ? at<const uint8_t*>(sector, 0x17C) : nullptr;
    const char* region = info && info[0xD7] < kAreas ? g_regionName(info[0xD7]) : nullptr;
    const std::string file = beside(path);
    if (FILE* out = file.empty() ? nullptr : std::fopen(file.c_str(), "wb"))
    {
        std::fprintf(out, "%s\n%s\n%d\n%s\n", kMagic, stampOf(header).c_str(), static_cast<int>(hero->level), region ? region : "");
        std::fclose(out);
        SavePicture::write(beside(path, ".jpg"));
    }
}

void SaveList::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        g_regionName.address = 0;
        LOG("Saves: their window is not as expected, it stays as the game has it");
        return;
    }
    std::memcpy(&g_askLoadText, reinterpret_cast<const void*>(g_askLoad + 1), sizeof(g_askLoadText));
    g_askLoadGo = g_askLoad + 5;
    uint8_t code[5] = {0xE9};
    const auto distance = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&askLoadStub) - g_askLoadGo);
    std::memcpy(code + 1, &distance, sizeof(distance));
    const bool details = Patch::redirectCall(g_fileCall, reinterpret_cast<const void*>(&setFile));
    const bool chosen = Patch::redirectCall(g_againCall, reinterpret_cast<const void*>(&chooseAgain));
    const bool questions = Patch::redirectCall(g_questionCall, reinterpret_cast<const void*>(&question));
    const bool load = Patch::write(g_askLoad, code, sizeof(code));
    uint8_t row[9] = {0xE9, 0, 0, 0, 0, 0x90, 0x90, 0x90, 0x90};
    const auto rowDistance = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&loadRowStub) - (g_loadRow + 5));
    std::memcpy(row + 1, &rowDistance, sizeof(rowDistance));
    const bool checked = Patch::write(g_loadRow, row, sizeof(row));
    const bool pictures = Patch::redirectCall(g_quickRowCall, reinterpret_cast<const void*>(&drawRow)) &&
        Patch::redirectCall(g_rowCall, reinterpret_cast<const void*>(&drawRow));
    // The figure only where its window is sure to drop it.
    Patch::begin();
    const bool closes = Patch::hook(g_origShow, g_show, &show, "saves' window show");
    if (Patch::commit() && closes && Patch::redirectCall(g_frameCall, reinterpret_cast<const void*>(&drawChosen)))
    {
        SaveHero::install();
    }
    LOG("Saves: details {}, the chosen one stays chosen {}, named in the questions {}, loaded from the menu without asking {}, checked before loading {}, pictures {}", details ? "on" : "off",
        chosen ? "on" : "off", questions ? "on" : "off", load ? "on" : "off", checked ? "on" : "off", pictures ? "on" : "off");
}
