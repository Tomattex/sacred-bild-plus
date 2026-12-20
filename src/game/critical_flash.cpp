#include "game/critical_flash.h"

#include "log.h"
#include "patch.h"
#include "sig.h"

#include <cstdint>

// The gate (ENG 005FA150, cdecl (id, type, word, mode)) keeps triples in a vector (ENG 00AD5C18): mode 1 asks that none
// matches, 2 adds one, 0 takes one out, where a word of -1 has the id name an effect object whose attribute 0x44 gives
// the id and the word in its place (ENG 005A61A0: the object it follows, +0x68, and the word +0x70). The critical hit
// (ENG 0056EF35, 0056F009) asks and adds (defender, 856, 0); its flash follows the defender with the word 0 (FX event
// 0x50, ENG 005A48BE). The burning bones of the arrows add (target, 788, 0x14) the same way (ENG 005BCD2A).
// sdk_DESTROY (ENG 005FC7E9): `mov eax, [edx+10h]; sub eax, 314h; je; sub eax, 44h; jne; push ebx (0); push -1;
// push 314h; push esi; call gate`, edx the object, its type at +0x10.
namespace
{
    uintptr_t g_pushType = 0;   // the `push 314h`

    const Sig::Entry kSigs[] = {
        {"destroyGateType", "8B 42 10 2D 14 03 00 00 74 05 83 E8 44 75 11 53 6A FF 68 14 03 00 00 56 E8", 18,
            Sig::Take::Match, &g_pushType},
    };
}

void CriticalFlash::install()
{
    if (Sig::resolve(kSigs) != 0)
    {
        LOG("Critical flash: the object's end is not there, a creature still flashes at its first critical hit alone");
        return;
    }
    // push dword ptr [edx+10h], the ending object's type; nop, nop
    constexpr uint8_t kPushType[] = {0xFF, 0x72, 0x10, 0x90, 0x90};
    if (Patch::verify(g_pushType, {0x68, 0x14, 0x03, 0x00, 0x00}) &&
        Patch::write(g_pushType, kPushType, sizeof(kPushType)))
    {
        LOG("Critical flash: every critical hit flashes");
    }
    else
    {
        LOG("Critical flash: patch site not as expected, left alone");
    }
}
