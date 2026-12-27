#include "game/quest_scripts.h"

#include "game/script_edits.h"
#include "game/script_state.h"
#include "log.h"
#include "patch.h"
#include "sacred/address.h"
#include "sig.h"

#include <cstdint>
#include <cstring>

namespace
{
    // The scripts' functions (a vector at ENG 00AAB708): 0x54 bytes each, the name first.
    struct Function
    {
        char name[0x40];
        int32_t offset;
        int32_t size;
        int32_t quest;
        uint8_t _4c[0x54 - 0x4C];
    };
    static_assert(sizeof(Function) == 0x54);
    struct FunctionList
    {
        Function* begin;
        Function* end;
    };

    // The runner (ENG 0046BA90, cdecl (place in the list, the object it runs for, flag) -> ran). Sacred Gear finds it by its
    // first bytes, in memory where the exe is encrypted on disk, so it is not hooked there but where it reads its first
    // argument, the frame made and ebx saved: `mov ebx, [esp+4088h]` (ENG 0046BAB0).
    struct Arguments
    {
        int32_t place;
        void* object;
        uint32_t flag;
    };
    using RunFn = uint8_t(__cdecl*)(int32_t place, void* object, uint32_t flag);
    constexpr uint32_t kReadFromStart = 0x20, kReadSize = 7;
    RunFn g_run = nullptr;
    uintptr_t g_read = 0;
    uintptr_t g_goOn = 0;       // after the read
    uintptr_t g_leave = 0;      // the runner's end with the result in al: the registers and the frame off, ret

    Sacred::Global<FunctionList> g_functions{};
    // SetObjState (ENG 0048AE90, thiscall on the interpreter (record, unused), ret 8): the state for a named object, kept for
    // later where it does not exist yet.
    Sacred::Thiscall<void(void* scripts, const uint8_t* record, uint32_t unused)> g_setObjState{};
    uintptr_t g_scripts = 0;

    const Sig::Entry kSigs[] = {
        {"scriptRunFunction_arguments", "E8 ?? ?? ?? ?? 53 8B 9C 24 88 40 00 00 55 83 CD FF 56 3B DD 57 74 69", 6,
            Sig::Take::Match, &g_read},
        {"scriptRunFunction_end", "B0 01 8B 8C 24 84 40 00 00 5F 5E 5D 5B", 2, Sig::Take::Match, &g_leave},
        {"scriptFunctions", "33 FF 8B 0D ?? ?? ?? ?? 8B 35 ?? ?? ?? ?? 2B CE B8 31 0C C3 30 F7 E9 C1 FA 04 8B C2 C1 E8 1F 03 "
            "D0 3B DA 73 11", 10, Sig::Take::Abs32, &g_functions},
        {"scriptInterpreter", "8D 94 24 94 00 00 00 51 52 B9 ?? ?? ?? ?? E8", 10, Sig::Take::Abs32, &g_scripts},
        {"SetObjState", "6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 81 EC 2C 03 00 00 8A 15", 0,
            Sig::Take::Match, &g_setObjState},
    };

    // The door of a dungeon, made by its sector's function. A door's name stands for a number that the next named object
    // may get once the hero has left the door's sector; unlocking it then unlocks that object, and the door is found
    // locked. Its sector's function has just made it here, so the name is the door's: once the quest has unlocked it,
    // it is unlocked again, as the quest's script does (to an unlocked door, open or not, that does nothing).
    struct Door
    {
        const char* function;
        const char* name;
        const char* var;        // the quest's variable
        uint32_t unlocked;      // its bit once the script unlocks the door
        const char* quest;
    };
    constexpr Door kDoors[] = {
        // Quest 2411: QIS_OnEnter2411 sets bit 1 and unlocks the gate.
        {"Sector38094Enter", "R24NQ11_T\xFCr", "2411", 1u << 1, "the scroll of Mhic'Dar-Mon"},
        // Quest 2201: postchange2201 sets bit 6 with the key's brain bowl and unlocks the cellar.
        {"Sector94054Enter", "R22_NQ1_T\xFCr1", "2201", 1u << 6, "the Spider Monster of Moorbrook"},
    };

    void unlock(const char* door)
    {
        // A record of the compiled scripts: SetObjState (2), its size, the name (tag 1), unlocked (tag 7).
        constexpr uint8_t kSetObjState = 2, kName = 1, kUnlocked = 7;
        uint8_t record[0x40] = {};
        const size_t name = std::strlen(door) + 1;
        const uint16_t size = static_cast<uint16_t>(4 + 1 + name + 1);
        record[0] = kSetObjState;
        std::memcpy(record + 2, &size, sizeof(size));
        record[4] = kName;
        std::memcpy(record + 5, door, name);
        record[5 + name] = kUnlocked;
        g_setObjState(reinterpret_cast<void*>(g_scripts), record, 0);
    }

    // The place whose run goes on without a look: ours.
    int32_t g_ours = -1;

    uint8_t run(const Arguments& a)
    {
        g_ours = a.place;
        return g_run(a.place, a.object, a.flag);
    }

    int32_t placeOf(const char* name)
    {
        const FunctionList& list = *g_functions;
        for (const Function* f = list.begin; f && f < list.end; ++f)
        {
            if (_strnicmp(f->name, name, sizeof(f->name)) == 0)
            {
                return static_cast<int32_t>(f - list.begin);
            }
        }
        return -1;
    }

    constexpr int32_t kGoOn = -1;
    constexpr int32_t kRan = 1;

    // Before the runner looks at its arguments: kGoOn, or the result to leave with.
    int32_t __cdecl before(Arguments* a)
    {
        if (a->place == g_ours)
        {
            g_ours = -1;
            return kGoOn;
        }
        const FunctionList& list = *g_functions;
        if (a->place <= 0 || !list.begin || a->place >= list.end - list.begin || ScriptState::networkGame())
        {
            return kGoOn;
        }
        const char* name = list.begin[a->place].name;
        auto is = [name](const char* other) { return _strnicmp(name, other, sizeof(Function::name)) == 0; };

        // The soldier's first words ask for "not met" (variable 52 without bit 2) or "met, no water" (bit 4 not set). Taking
        // the bottle first sets both, before he exists; the words he then needs are his next ones.
        constexpr int32_t kMetWithWater = 1 << 2 | 1 << 4;
        if (is("Dialog:DlgSterbenderSoldat52"))
        {
            const int32_t* var = ScriptState::var("52");
            const int32_t next = var && (*var & kMetWithWater) == kMetWithWater ? placeOf("Dialog:DlgSterbenderSoldat53") : -1;
            if (next > 0)
            {
                LOG("Quest scripts: the dying soldier takes the water that was found before him");
                a->place = next;
            }
            return kGoOn;
        }

        // The scene in which quest 602's knight walks off: ok1_602 sends the knight, 17136, one step and then goes on with
        // 17163, the trader of quest 1202, wherever he is, and ritterweg_602 deletes that one as he arrives. Neither does
        // anything else, and the knight goes with Dialog:auftrag602.
        if (is("ok1_602") || is("ritterweg_602"))
        {
            LOG("Quest scripts: Tussock the Trader stays (quest 602's script sends him away for its knight)");
            return kRan;
        }

        // Leaving Vladimir's house: variable 2002 at bit 0 (the first offer) goes to bit 30 (fighting), whether the quest was
        // taken or not, and nothing he says asks for that alone. 2002a, the round, exists once it was taken.
        constexpr int32_t kOffered = 1 << 0, kFighting = 1 << 30;
        if (is("OMO-1tpraus20.2c"))
        {
            int32_t* var = ScriptState::var("2002");
            if (!var || !(*var & kOffered) || ScriptState::var("2002a"))
            {
                return kGoOn;
            }
            *var &= ~kOffered;
            const uint8_t ran = run(*a);
            var = ScriptState::var("2002");
            if (var)
            {
                *var |= kOffered;
            }
            return ran;
        }
        if (is("Dialog:auftrag2002"))
        {
            int32_t* var = ScriptState::var("2002");
            if (var && *var == kFighting && !ScriptState::var("2002a") &&
                !(ScriptState::quest(2002) & (ScriptState::kQuestTaken | ScriptState::kQuestEnded)))
            {
                LOG("Quest scripts: Vladimir offers Panem et Circenses again");
                *var = kOffered;
            }
            return kGoOn;
        }

        // Jacquaire (quest 9006): once he is escorted out of the forest, only a box of six cells there makes him come to
        // Braverock, where he has two quests more. Any region that the hero enters does it now.
        constexpr int32_t kEscorted = 1 << 11, kNext = 1 << 14 | 1 << 15;
        if (_strnicmp(name, "Region", 6) == 0 && strnlen(name, sizeof(Function::name)) > 11 &&
            _stricmp(name + strnlen(name, sizeof(Function::name)) - 5, "Enter") == 0)
        {
            const int32_t* goodies = ScriptState::var("goodies");
            if (goodies && (*goodies & kEscorted) && !(*goodies & (kNext | 1 << ScriptEdits::kJacquaireCame)))
            {
                constexpr unsigned kCall = 22;
                if (ScriptEdits::run(ScriptEdits::record(kCall, ScriptEdits::text("OMO9006rg6_goodie1_waldrand"))))
                {
                    LOG("Quest scripts: Jacquaire waits in Braverock");
                }
            }
            return kGoOn;
        }

        for (const Door& door : kDoors)
        {
            if (is(door.function))
            {
                const uint8_t ran = run(*a);
                const int32_t* var = ScriptState::var(door.var);
                if (var && (*var & door.unlocked))
                {
                    static const Door* s_logged = nullptr;
                    if (s_logged != &door)
                    {
                        s_logged = &door;
                        LOG("Quest scripts: the door of {} is unlocked, its quest did so before", door.quest);
                    }
                    unlock(door.name);
                }
                return ran;
            }
        }
        return kGoOn;
    }

    __declspec(naked) void readStub()
    {
        __asm
        {
            lea eax, [esp + 0x4088]
            push eax
            call before
            add esp, 4
            cmp eax, -1
            jne leave_
            mov ebx, [esp + 0x4088]
            jmp dword ptr [g_goOn]
        leave_:
            push ebp
            push esi
            push edi
            jmp dword ptr [g_leave]
        }
    }
}

void QuestScripts::install()
{
    if (Sig::resolve(kSigs) != 0 || !ScriptState::resolve())
    {
        LOG("Quest scripts: the script runner is not the expected one, some quests can still end in a dead end");
        return;
    }
    g_run = reinterpret_cast<RunFn>(g_read - kReadFromStart);
    g_goOn = g_read + kReadSize;
    uint8_t jump[kReadSize] = {0xE9, 0, 0, 0, 0, 0x90, 0x90};
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(&readStub) - (g_read + 5));
    std::memcpy(jump + 1, &rel, sizeof(rel));
    if (Patch::write(g_read, jump, sizeof(jump)))
    {
        LOG("Quest scripts: the dead ends of quests 52, 1202, 2002, 2201 and 2411 are mended");
    }
}
