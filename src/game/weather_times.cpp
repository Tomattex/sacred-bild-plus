#include "game/weather_times.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <windows.h>
#include <cstdint>
#include <cstring>

// The view's weather (ENG 00625290, cWorldView0's, every frame) walks the four weather entries of the sector it shows
// (a type: 0 rain, 1 fog, 2 snow; the shortest and the longest time off and on in seconds; the least and the most
// intensity). Each kind has one timer of real milliseconds (ENG 00AD77B4 rain, 00AD77B0 fog, 00AD77B8 snow): once it
// passes, a kind that falls (the weather's flags, renderer +0x10: 1 rain, 2 fog, 0x10 snow) stops and takes a time
// off, else it starts and takes a time on. A time is `1000 * (shortest + (longest - shortest) * (1 / b))`, b the next
// byte of a table of 256 (ENG 0095FA84, its index 00AD77C0): `fild b; fdivr [1.0]; ... fsub; fmulp; fadd`, in nine
// places of the function. The snow's test is `mov dl, [eax+10h]; and dl, 1` (the rain's flag; ENG 0062545C).
namespace
{
    uintptr_t g_choose = 0;
    uintptr_t g_snowTest = 0;
    constexpr size_t kChooseSize = 0xE9B;       // to its ret (ENG 0062612A)
    constexpr size_t kTimes = 9;                // three kinds: the first time off, a time on, a time off
    constexpr uint8_t kSnow = 0x10;

    // `fdivr [1.0]` becomes `fdiv [255.0]`: the byte's share of the span.
    const float kByteMax = 255.0f;

    const Sig::Entry kSigs[] = {
        {"weatherChoose",
            "55 8B EC 83 E4 F8 6A FF 68 ?? ?? ?? ?? 64 A1 00 00 00 00 50 64 89 25 00 00 00 00 81 EC 40 02 00 00 53 55 8B "
            "E9 56 57",
            0, Sig::Take::Match, &g_choose},
        // `mov dl, [eax+10h]; and dl, 1; mov [esp+1Bh], dl; jnz` of the snow (the rain's jumps further).
        {"weatherSnowTest", "8A 50 10 80 E2 01 88 54 24 1B 0F 85 A9 01 00 00", 3, Sig::Take::Match, &g_snowTest},
    };

    // Whether `addr` holds a float 1.0 in the exe's image.
    bool holdsOne(uintptr_t addr)
    {
        const auto* base = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
        const auto* nt =
            reinterpret_cast<const IMAGE_NT_HEADERS32*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
        const uintptr_t start = reinterpret_cast<uintptr_t>(base);
        if (addr < start || addr + sizeof(float) > start + nt->OptionalHeader.SizeOfImage)
        {
            return false;
        }
        float value = 0;
        std::memcpy(&value, reinterpret_cast<const void*>(addr), sizeof(value));
        return value == 1.0f;
    }

    // The nine `fdivr dword ptr [1.0]` (D8 3D addr) of the function, 0 when they are not nine.
    size_t findTimes(uintptr_t (&sites)[kTimes])
    {
        size_t found = 0;
        const auto* code = reinterpret_cast<const uint8_t*>(g_choose);
        for (size_t i = 0; i + 6 <= kChooseSize; ++i)
        {
            uint32_t operand = 0;
            std::memcpy(&operand, code + i + 2, sizeof(operand));
            if (code[i] == 0xD8 && code[i + 1] == 0x3D && holdsOne(operand))
            {
                if (found == kTimes)
                {
                    return 0;
                }
                sites[found++] = g_choose + i;
            }
        }
        return found == kTimes ? found : 0;
    }
}

void WeatherTimes::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Weather times: the weather's code is not there, the snow may never stop");
        return;
    }
    const bool snow = Patch::verify(g_snowTest, {0x80, 0xE2, 0x01}) && Patch::value<uint8_t>(g_snowTest + 2, kSnow);
    uintptr_t sites[kTimes] = {};
    bool times = findTimes(sites) == kTimes;
    for (size_t i = 0; times && i < kTimes; ++i)
    {
        uint8_t code[6] = {0xD8, 0x35};         // fdiv dword ptr [kByteMax]
        const uint32_t operand = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&kByteMax));
        std::memcpy(code + 2, &operand, sizeof(operand));
        times = Patch::write(sites[i], code, sizeof(code));
    }
    LOG("Weather times: the snow stops by its own flag {}, times span the entries' ranges {}", snow ? "on" : "off",
        times ? "on" : "off");
}
