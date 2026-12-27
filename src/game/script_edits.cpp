#include "game/script_edits.h"

#include "game/script_state.h"
#include "game/sound_names.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <unordered_set>
#include <vector>

namespace
{
    using ScriptEdits::Code;

    // The scripts' functions (a vector at ENG 00AAB708): 0x54 bytes each, the name first, then where its code is in the
    // running script set's file, its size, its quest (-1: none) and whether it deleted itself.
    struct Function
    {
        char name[0x40];
        int32_t offset;
        int32_t size;
        int32_t quest;
        int32_t _4c;
        uint8_t deleted;
        uint8_t _51[3];
    };
    static_assert(sizeof(Function) == 0x54);
    struct FunctionList
    {
        Function* begin;
        Function* end;
    };

    // The runner (ENG 0046BA90) reads a function's code from the file into 4000h bytes on its stack (`fread(code, 1, size,
    // file)`, ENG 0046BD01; ebx is the function's place in the list) and runs its records one by one while their place is below
    // the function's size (ENG 0046BD18, `mov edx, [esp+14h]; cmp edx, [esi+eax+44h]`). Both are taken over: the code is
    // corrected once it is read, and the loop compares with the corrected size. The list itself, which savegames keep, stays.
    constexpr size_t kMostCode = 0x4000;
    using ReadFn = size_t(__cdecl*)(void* to, size_t one, size_t size, void* file);
    ReadFn g_readFile = nullptr;
    uintptr_t g_readCall = 0, g_readTarget = 0;
    uintptr_t g_sizeCheck = 0;
    Sacred::Global<FunctionList> g_functions{};

    // The two lookups of a function by its name (its place, ENG 00460590, and running it, ENG 0046BF40) walk the list with `call
    // stricmp` on (the name, a function's) and then compare the lengths, the name's kept at [esp+10h]. Sacred Gear finds both
    // lookups by their first bytes, in memory where the exe is encrypted on disk, so only these calls are taken over.
    using CompareFn = int(__cdecl*)(const char* name, const char* function);
    CompareFn g_compare = nullptr;
    uintptr_t g_compareTarget = 0;
    uintptr_t g_compareCalls[2] = {};
    // The runner itself, up to its argument's read (quest_scripts.cpp hooks that).
    using RunFn = uint8_t(__cdecl*)(int32_t place, void* object, uint32_t flag);
    uintptr_t g_run = 0;

    const Sig::Entry kSigs[] = {
        {"scriptReadCode", "8B 44 16 44 50 6A 01 51 E8 ?? ?? ?? ?? 83 C4 28 89 7C 24 14 89 1D", 8, Sig::Take::Match, &g_readCall},
        {"scriptReadFile", "8B 44 16 44 50 6A 01 51 E8 ?? ?? ?? ?? 83 C4 28 89 7C 24 14 89 1D", 9, Sig::Take::Rel32,
            &g_readTarget},
        {"scriptSizeCheck", "A1 ?? ?? ?? ?? 8B 54 24 14 3B 54 06 44 0F 8D", 5, Sig::Take::Match, &g_sizeCheck},
        {"scriptFunctionList", "A1 ?? ?? ?? ?? 8B 54 24 14 3B 54 06 44 0F 8D", 1, Sig::Take::Abs32, &g_functions},
        {"scriptFindCompare", "8B 54 24 18 8D 0C 33 51 52 E8 ?? ?? ?? ?? 8B 35 ?? ?? ?? ?? 83 C4 08 85 C0 75 15 8D 3C 33", 9,
            Sig::Take::Match, &g_compareCalls[0]},
        {"scriptRunCompare", "8B 54 24 18 8D 0C 2E 51 52 E8 ?? ?? ?? ?? 8B 35 ?? ?? ?? ?? 83 C4 08 85 C0 75 15 8D 3C 2E", 9,
            Sig::Take::Match, &g_compareCalls[1]},
        {"scriptCompare", "8B 54 24 18 8D 0C 2E 51 52 E8 ?? ?? ?? ?? 8B 35 ?? ?? ?? ?? 83 C4 08 85 C0 75 15 8D 3C 2E", 10,
            Sig::Take::Rel32, &g_compareTarget},
        {"scriptRunner", "6A FF 64 A1 00 00 00 00 68 ?? ?? ?? ?? 50 B8 74 40 00 00 64 89 25 00 00 00 00", 0, Sig::Take::Match,
            &g_run},
    };

    // The operations used here (a record is the operation, its size with these four bytes, and its arguments).
    enum Op : uint16_t
    {
        kCreateNpc = 1, kExitQuest = 15, kCall = 22, kText = 26, kQuestBook = 53, kSetTimer = 56, kIf = 58, kElse = 59, kElseIf = 66,
        kEndIf = 62, kCompassObject = 64, kDelNpc = 55, kSetVarBit = 68, kPopup = 95, kPlaySound = 104,
    };
    constexpr size_t kHead = 4;
    constexpr char kTagText = 0x1E, kTagClass = 0x52, kTagMinutes = 0x38, kTagSet = 0x49, kTagClear = 0x4A;
    using ScriptEdits::kJacquaireCame;

    struct Record
    {
        uint16_t op;
        uint16_t size;
    };

    Code playSound(const std::string& name)
    {
        return ScriptEdits::record(kPlaySound, ScriptEdits::text(name.c_str()));
    }

    Code log(int quest, const char* line)
    {
        return ScriptEdits::record(kQuestBook, ScriptEdits::number(quest) + ScriptEdits::number(1) + ScriptEdits::text(line));
    }

    Code ifThen(const std::string& condition, const Code& then, const Code& otherwise = {})
    {
        // `ELSE` ends the block; what follows it up to the bare record 62 runs where nothing before it did.
        return ScriptEdits::record(kIf, condition) + then + ScriptEdits::record(kElse) +
            (otherwise.empty() ? ScriptEdits::record(kEndIf) : otherwise);
    }

    std::string isClass(const char* type)
    {
        return ScriptEdits::text(type, kTagClass);
    }

    // The hero's own voice, a sample for each class: `%s` stands for its short name.
    struct HeroClass
    {
        const char* type;
        const char* voice;
    };
    constexpr HeroClass kClasses[] = {
        {"TYPE_NPC_GLADIATOR", "GLAD"}, {"TYPE_NPC_SERAPHIM", "SERA"}, {"TYPE_NPC_ELVE", "HELF"}, {"TYPE_NPC_DARKELVE", "DELF"},
        {"TYPE_NPC_VAMPIRELADY", "VAMP"}, {"TYPE_NPC_MAGICIAN", "MAGE"}, {"TYPE_NPC_DAEMONIN", "DEMON"}, {"TYPE_NPC_ZWERG", "DWARF"},
    };
    Code heroSays(const char* format, size_t classes)
    {
        Code code;
        for (size_t i = 0; i < classes; ++i)
        {
            char name[64];
            std::snprintf(name, sizeof(name), format, kClasses[i].voice);
            code += ScriptEdits::record(i ? kElseIf : kIf, isClass(kClasses[i].type)) + playSound(name);
        }
        return code + ScriptEdits::record(kElse) + ScriptEdits::record(kEndIf);
    }
    constexpr size_t kAllClasses = std::size(kClasses), kFirstSix = 6;

    // What to do with the first record of the operation `op` whose arguments hold the text `has` (without case).
    enum class Do
    {
        Replace, Before, After, Drop,
        Swap,       // the text `has` in it by `with`
        Start,      // `with` before the function's first record
        End,        // and after its last
    };
    struct Edit
    {
        const char* function;
        Do what;
        uint16_t op;
        const char* has;
        std::string with;
    };

    std::vector<Edit> makeEdits()
    {
        using namespace ScriptEdits;
        const auto nobody = [](const char* demon, const char* others) {
            return ifThen(isClass("TYPE_NPC_DAEMONIN"), playSound(demon), playSound(others) + record(kEndIf));
        };
        return {
            // Lost quests that the log calls completed. Quests 1303 and 1502 write "failed" with the last talk.
            {"zeit1303", Do::Drop, kQuestBook, "NQ_Log_Qend", {}},
            {"lose1502", Do::Drop, kQuestBook, "NQ_Log_Qend", {}},
            {"zeit1703", Do::Swap, kQuestBook, "NQ_Log_Qend", "NQ_Log_Qfail"},
            {"lose1703", Do::Drop, kQuestBook, "NQ_LOG_QFAIL", {}},     // QIS_OnLose1703 writes it
            {"QIS_OnLose9000", Do::Swap, kQuestBook, "NQ_Log_Qend", "NQ_Log_Qfail"},
            {"QIS_OnLose670", Do::Swap, kQuestBook, "NQ_Log_Qend", "NQ_Log_Qfail"},
            // Captain Pigface: "his head has been separated from his neck" is for a hero who has it already.
            {"QIS_OnEnter1001", Do::Drop, kQuestBook, "R10NQ01_Log_Qziel01", {}},
            {"QIS_OnEnter1001", Do::After, kElse, nullptr, log(1001, "Res:R10NQ01_Log_Qziel01") +
                record(kCompassObject, text("Res:17042"))},
            // Snow of Ancaria (1401): the soldiers' order is another function's name, and the 24 hours only wrote "completed".
            {"QIS_OnEnter1401", Do::Swap, kCreateNpc, "attack1401", "attacke1401"},
            {"zeit1401", Do::Drop, kQuestBook, "NQ_Log_Qend", {}},
            // Arachnophobia won on a second try has no line after the lost one's.
            {"btn_ok_10255_sieg", Do::Before, kExitQuest, nullptr, log(10255, "res:NQ_Log_Qend")},
            // Two statues of Underworld opened the window of Ancaria's.
            {"PowerupUW0", Do::Swap, kPopup, "Powerup_Statue", "Powerup_StatueUW"},
            {"PowerupUW1", Do::Swap, kPopup, "Powerup_Statue", "Powerup_StatueUW"},
            // The accused of Hedgenton: the seven days that the judge gives, from the start.
            {"QIS_OnEnter1703", Do::Replace, kSetTimer, "zeit1703",
                record(kSetTimer, number(1703) + number(10080).replace(0, 1, 1, kTagMinutes) + text("zeit1703"))},

            // Jacquaire's coming to Braverock (quest_scripts.cpp also asks for it): once, which bit 27 of his quests' variable,
            // free in the scripts, keeps.
            {"OMO9006rg6_goodie1_waldrand", Do::Replace, kIf, "goodies", record(kIf, bit(kTagSet, 11, "goodies") +
                bit(kTagClear, kJacquaireCame, "goodies")) + record(kSetVarBit, text("goodies") + number(kJacquaireCame)) +
                record(kDelNpc, text("res:17523"))},

            // Voices that read another text than the one shown.
            {"Dialog:auftrag22", Do::Swap, kPlaySound, "HQ_3_4_2_DELF_NPC_AUFTRAG_QSTART", "HQ_3_4_3_DELF_NPC_AUFTRAG_QSTART2"},
            {"Dialog:dlg_shaddar_hq_43", Do::Swap, kPlaySound, "HQ_4_3_NPC_KOMMENTAR_SHADDAR", "HQ_4_3_NPC_AUFTRAG_QZIEL"},
            // The first talks of the Dwarf's and the Daemon's campaigns: the samples go by other names than the texts.
            {"Dialog:dlg_HQDWARF_Weston01", Do::After, kText, nullptr, playSound("NPCWILIAM_TEXT_1_1")},
            {"Dialog:dlg_HQDWARF_Romata03", Do::After, kText, "HQ_3_1_4_DWA_NPC_AUFTRAG_QSTART", playSound("NPCROMATA_TEXT_2_1")},
            {"Dialog:dlg_HQRomata03", Do::After, kText, "HQ_3_1_3_DEM_NPC_AUFTRAG_QSTART", playSound("NPCROMATA_TEXT_3_1")},
            // The hero at the Matriarch's locked door (six classes), and in the last chapter.
            {"OMO61Delfenheim61", Do::End, 0, nullptr, heroSays("SC%s_AUDIO_6_3", kFirstSix)},
            {"Init81", Do::End, 0, nullptr, heroSays("SC%s_AUDIO_8_1_2", kAllClasses)},
            {"GAMEFINALWIN81_3", Do::End, 0, nullptr, heroSays("SC%s_AUDIO_8_1_1", kAllClasses)},
            // Shaddar's words as the fight at his altar starts and as he dies; his groan a moment later would cut them.
            {"steve_test", Do::Start, 0, nullptr, playSound("HQ_SOUND_8_1_1_NPCSHADDAR_QOFFEN01")},
            {"GAMEFINALWIN81", Do::Swap, kPlaySound, "BOSS_SHADDAR01_CRITHIT03", "HQ_SOUND_8_1_1_NPCSHADDAR_QZIEL"},
            {"GAMEFINALWIN81_2", Do::Drop, kPlaySound, "BOSS_SHADDAR01_CRITHIT02", {}},
            // Anducar's: to his guards, as he takes the fight himself (the priest's murmur stood there, twice), and as he dies.
            {"endkampf_go", Do::Start, 0, nullptr, nobody("HQ_5_6_NPC_KOMMENTAR1_DEMON", "HQ_5_6_NPC_KOMMENTAR1_NODEMON")},
            {"QIS_OnEnter56", Do::Replace, kPlaySound, "HQ_0_1_NPC_KOMMENTAR_ALCALATA1",
                nobody("HQ_5_6_NPC_KOMMENTAR2_DEMON", "HQ_5_6_NPC_KOMMENTAR2_NODEMON")},
            {"QIS_OnEnter56", Do::Drop, kPlaySound, "HQ_0_1_NPC_KOMMENTAR_ALCALATA1", {}},
            {"the_end_of_uw", Do::Start, 0, nullptr,
                nobody("HQ_5_6_NPC_KOMMENTAR3_DIES_DEMON", "HQ_5_6_NPC_KOMMENTAR3_DIES_NODEMON")},
        };
    }
    std::vector<Edit> g_edits;

    // The names the scripts call that no script has, and the functions they mean.
    struct Alias
    {
        const char* wrong;
        const char* right;
    };
    constexpr Alias kAliases[] = {
        // The farmer Thomas (11110, Underworld): his place on the map lacks the quote that his function's name ends with.
        {"OMO-1StartBaur", "OMO-1StartBaur\""},
        // Snow of Ancaria: what the soldiers do as they see the hero.
        {"schmugler1402", "schmuggler1402"},
        {"attack1401", "attacke1401"},
        // Two chests: a neighbour's function (of the same content), and the one's own with a digit too many.
        {"fillchest_chestR7_19", "fillchest_chestR7_18"},
        {"fillchest_chest_Pilzwald_1331", "fillchest_chest_Pilzwald_133"},
    };

    // In place of stricmp: a name of ours also meets the function it means. The lookup then compares the lengths: the
    // name's, in its frame 10h above its own two arguments, becomes the function's.
    int __cdecl compareNames(const char* name, const char* function)
    {
        const int result = g_compare(name, function);
        if (result == 0 || ScriptState::networkGame())
        {
            return result;
        }
        for (const Alias& a : kAliases)
        {
            if (_stricmp(function, a.right) == 0 && _stricmp(name, a.wrong) == 0)
            {
                *reinterpret_cast<size_t*>(reinterpret_cast<uint8_t*>(&name) + 8 + 0x10) = std::strlen(function);
                LOG("Script edits: {} runs as {}", a.wrong, a.right);
                return 0;
            }
        }
        return result;
    }

    // The place of `what` in the record's arguments, without case; npos if it is not there.
    size_t findText(const char* at, size_t size, const char* what)
    {
        const size_t length = std::strlen(what);
        for (size_t i = 0; i + length <= size; ++i)
        {
            if (_strnicmp(at + i, what, length) == 0)
            {
                return i;
            }
        }
        return std::string::npos;
    }

    // The records' places; empty if the code is not made of whole records.
    std::vector<size_t> recordsOf(const Code& code)
    {
        std::vector<size_t> places;
        size_t at = 0;
        while (at + kHead <= code.size())
        {
            const auto* r = reinterpret_cast<const Record*>(code.data() + at);
            if (r->size < kHead || at + r->size > code.size())
            {
                return {};
            }
            places.push_back(at);
            at += r->size;
        }
        return at == code.size() ? places : std::vector<size_t>{};
    }

    const Record& recordAt(const Code& code, size_t at)
    {
        return *reinterpret_cast<const Record*>(code.data() + at);
    }

    // A record with the text `has` in its arguments replaced by `with`, where it is whole (its 0 follows).
    Code swapped(const Code& code, size_t at, const char* has, const std::string& with)
    {
        const Record& r = recordAt(code, at);
        Code out = code.substr(at + kHead, r.size - kHead);
        const size_t place = findText(out.data(), out.size(), has);
        const size_t length = std::strlen(has);
        if (place == std::string::npos || place + length >= out.size() || out[place + length] != 0)
        {
            return code.substr(at, r.size);
        }
        out.replace(place, length, with);
        return ScriptEdits::record(r.op, out);
    }

    bool apply(Code& code, const Edit& edit)
    {
        if (edit.what == Do::Start || edit.what == Do::End)
        {
            code.insert(edit.what == Do::Start ? 0 : code.size(), edit.with);
            return true;
        }
        for (size_t at : recordsOf(code))
        {
            const Record r = recordAt(code, at);
            if (r.op != edit.op || (edit.has && findText(code.data() + at + kHead, r.size - kHead, edit.has) == std::string::npos))
            {
                continue;
            }
            switch (edit.what)
            {
            case Do::Before: code.insert(at, edit.with); break;
            case Do::After: code.insert(at + r.size, edit.with); break;
            case Do::Swap: code.replace(at, r.size, swapped(code, at, edit.has, edit.with)); break;
            default: code.replace(at, r.size, edit.with); break;    // Replace, Drop
            }
            return true;
        }
        return false;
    }

    // The scripts of 50 places ask for the hero's class by two names that the game's list of types lacks
    // (ENG 0043CD90): the Dwarf and the Daemon never said their lines there.
    bool classNames(Code& code)
    {
        bool changed = false;
        for (const Alias& a : {Alias{"TYPE_NPC_DEMON", "TYPE_NPC_DAEMONIN"}, Alias{"TYPE_NPC_DWARF", "TYPE_NPC_ZWERG"}})
        {
            const std::string tagged = std::string(1, kTagClass) + a.wrong;
            Code out;
            for (size_t at : recordsOf(code))
            {
                const Record& r = recordAt(code, at);
                const bool here = (r.op == kIf || r.op == kElseIf) &&
                    findText(code.data() + at + kHead, r.size - kHead, tagged.c_str()) != std::string::npos;
                out += here ? swapped(code, at, a.wrong, a.right) : code.substr(at, r.size);
                changed = changed || here;
            }
            if (!out.empty())
            {
                code = std::move(out);
            }
        }
        return changed;
    }

    // A dialogue whose text has a recorded voice of the same name, and no sound in its branch: the voice plays. (In the
    // 16 script sets of the campaigns: ten lines of six dialogues, all of them meant to be heard.)
    bool muteTexts(Code& code)
    {
        const std::vector<size_t> places = recordsOf(code);
        struct Insert
        {
            size_t at;
            Code sound;
        };
        std::vector<Insert> inserts;
        std::vector<Insert> branch;
        bool sound = false;
        const auto close = [&] {
            if (!sound)
            {
                inserts.insert(inserts.end(), branch.begin(), branch.end());
            }
            branch.clear();
            sound = false;
        };
        for (size_t at : places)
        {
            const Record& r = recordAt(code, at);
            if (r.op == kIf || r.op == kElseIf || r.op == kElse || r.op == kEndIf)
            {
                close();
            }
            sound = sound || r.op == kPlaySound;
            const char* arguments = code.data() + at + kHead;
            if (r.op == kText && r.size > kHead + 2 && arguments[0] == kTagText)
            {
                const std::string key(arguments + 1, strnlen(arguments + 1, r.size - kHead - 1));
                if (key.find('+') == std::string::npos && SoundNames::known(key.c_str()))
                {
                    branch.push_back({at + r.size, playSound(key)});
                }
            }
        }
        close();
        for (size_t i = inserts.size(); i-- > 0;)
        {
            code.insert(inserts[i].at, inserts[i].sound);
        }
        return !inserts.empty();
    }

    // The code as it runs.
    Code corrected(const Function& function, const Code& read)
    {
        Code code = read;
        if (ScriptState::networkGame() || recordsOf(read).empty())
        {
            return code;
        }
        for (const Edit& edit : g_edits)
        {
            if (_strnicmp(function.name, edit.function, sizeof(function.name)) == 0 && !apply(code, edit))
            {
                LOG("Script edits: {} has not the record expected, left alone", edit.function);
            }
        }
        classNames(code);
        if (_strnicmp(function.name, "Dialog:", 7) == 0)
        {
            muteTexts(code);
        }
        if (code.size() > kMostCode)
        {
            return read;
        }
        if (code != read)
        {
            static std::unordered_set<std::string> s_logged;
            if (s_logged.insert(function.name).second)
            {
                LOG("Script edits: {} corrected ({} -> {} bytes)", std::string(function.name, strnlen(function.name,
                    sizeof(function.name))), read.size(), code.size());
            }
        }
        return code;
    }

    // The size of what a function runs, by its place, where that is not its own size. A function's place, offset and size
    // stand for it: the list changes with the script set.
    struct Running
    {
        int32_t offset = 0;
        int32_t size = 0;
        int32_t runs = -1;
    };
    std::vector<Running> g_running;
    Code g_ours;                    // what run() wants run, taken by the next read

    // `place` is the reading function's.
    size_t __cdecl readCode(int32_t place, void* to, size_t one, size_t size, void* file)
    {
        const FunctionList& list = *g_functions;
        const size_t read = g_readFile(to, one, size, file);
        if (place < 0 || place >= list.end - list.begin || read != size || size > kMostCode)
        {
            g_ours.clear();
            return read;
        }
        const Function& function = list.begin[place];
        Code code;
        if (!g_ours.empty())
        {
            code.swap(g_ours);
        }
        else
        {
            code = corrected(function, Code(static_cast<const char*>(to), size));
        }
        std::memcpy(to, code.data(), code.size());
        if (g_running.size() <= static_cast<size_t>(place))
        {
            g_running.resize(static_cast<size_t>(list.end - list.begin));
        }
        g_running[static_cast<size_t>(place)] = {function.offset, function.size, static_cast<int32_t>(code.size())};
        return read;
    }

    int32_t __cdecl sizeOf(int32_t place)
    {
        const Function& function = g_functions->begin[place];
        if (static_cast<size_t>(place) < g_running.size())
        {
            const Running& r = g_running[static_cast<size_t>(place)];
            if (r.runs >= 0 && r.offset == function.offset && r.size == function.size)
            {
                return r.runs;
            }
        }
        return function.size;
    }

    // In place of the call of fread: ebx is the function's place.
    __declspec(naked) void readStub()
    {
        __asm
        {
            push dword ptr [esp + 0x10]     // the file, the size, the ones and where to
            push dword ptr [esp + 0x10]
            push dword ptr [esp + 0x10]
            push dword ptr [esp + 0x10]
            push ebx
            call readCode
            add esp, 0x14
            ret
        }
    }

    // In place of `mov edx, [esp+14h]; cmp edx, [esi+eax+44h]`: eax (the list) and the flags are used after it.
    __declspec(naked) void sizeStub()
    {
        __asm
        {
            push eax
            push ebx
            call sizeOf
            add esp, 4
            mov edx, dword ptr [esp + 0x1C]     // 14h, the return address and eax
            cmp edx, eax
            pop eax
            ret
        }
    }
}

std::string ScriptEdits::number(int value)
{
    std::string out(5, '\x0B');
    std::memcpy(out.data() + 1, &value, sizeof(value));
    return out;
}

std::string ScriptEdits::text(const char* value, char tag)
{
    std::string out(1, tag);
    out.append(value);
    out.push_back('\0');
    return out;
}

std::string ScriptEdits::bit(char tag, int bit, const char* var)
{
    std::string out(5, tag);
    std::memcpy(out.data() + 1, &bit, sizeof(bit));
    out.append(var);
    out.push_back('\0');
    return out;
}

ScriptEdits::Code ScriptEdits::record(unsigned op, const std::string& arguments)
{
    const Record r{static_cast<uint16_t>(op), static_cast<uint16_t>(kHead + arguments.size())};
    return Code(reinterpret_cast<const char*>(&r), sizeof(r)) + arguments;
}

bool ScriptEdits::run(const Code& code)
{
    const FunctionList& list = *g_functions;
    if (!g_readFile || !list.begin || code.empty() || code.size() > kMostCode || !g_ours.empty())
    {
        return false;
    }
    // A chest's function stands in for ours: the runner reads its code, and gets ours.
    static int32_t s_place = 0;
    const auto usable = [&list](int32_t place) {
        const Function& f = list.begin[place];
        return f.quest == -1 && f.size > 0 && !f.deleted && _strnicmp(f.name, "fillchest_", 10) == 0;
    };
    const auto count = static_cast<int32_t>(list.end - list.begin);
    if (s_place <= 0 || s_place >= count || !usable(s_place))
    {
        for (s_place = 1; s_place < count && !usable(s_place); ++s_place) {}
    }
    if (s_place >= count)
    {
        s_place = 0;
        return false;
    }
    g_ours = code;
    const bool ran = reinterpret_cast<RunFn>(g_run)(s_place, nullptr, 0) != 0 && g_ours.empty();
    g_ours.clear();
    return ran;
}

void ScriptEdits::install()
{
    if (Sig::resolve(kSigs) != 0 || !ScriptState::resolve())
    {
        LOG("Script edits: the scripts' runner is not the expected one, their mistakes stay");
        return;
    }
    if (!Patch::verify(g_sizeCheck, {0x8B, 0x54, 0x24, 0x14, 0x3B, 0x54, 0x06, 0x44}))
    {
        LOG("Script edits: patch site not as expected, left alone");
        return;
    }
    g_edits = makeEdits();
    g_readFile = reinterpret_cast<ReadFn>(g_readTarget);
    uint8_t call[8] = {0xE8, 0, 0, 0, 0, 0x90, 0x90, 0x90};
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&sizeStub) - (g_sizeCheck + 5));
    std::memcpy(call + 1, &rel, sizeof(rel));
    // The size first: with the code as it is in the file, both are the game's own.
    const bool edits = Patch::write(g_sizeCheck, call, sizeof(call)) &&
        Patch::redirectCall(g_readCall, reinterpret_cast<const void*>(&readStub));
    if (!edits)
    {
        g_readFile = nullptr;
    }
    g_compare = reinterpret_cast<CompareFn>(g_compareTarget);
    bool names = true;
    for (uintptr_t site : g_compareCalls)
    {
        names = Patch::redirectCall(site, reinterpret_cast<const void*>(&compareNames)) && names;
    }
    LOG("Script edits: {} corrections of the scripts {}, {} misspelt names {}", g_edits.size(), edits ? "on" : "off",
        std::size(kAliases), names ? "on" : "off");
}
