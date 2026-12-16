#pragma once
#include <windows.h>

struct IDirect3DDevice7;

namespace Sacred
{
    struct cUI_Manager;
}

// Sets of the heroes on the pedestals (Save\HeroNN.pax: the heroes of LAN and Open Internet games, of a new
// campaign's Import and of the character export). Set 1 is the game's own files; while set N > 1 is chosen, every
// Save\HeroNN.pax the game opens, copies, deletes or looks at is Save\Sets\N\HeroNN.pax instead, so set 1 stays as the
// game left it, for the game without SacredBild too. The character screens of those games and of a new campaign show
// the set with arrows to switch; the character export in game shows it without them (leaving a LAN game exports the
// hero once more, into the set chosen then).
// The choice is kept in SacredBild.ini ([Game] HeroSet).
namespace HeroSets
{
    // After MappedFiles: its file import hooks go in front of the others.
    void install();
    // After the UI manager drew, in its UI scope.
    void draw(Sacred::cUI_Manager* manager, IDirect3DDevice7* device);
    // From the main window's procedure, before the game's: the arrows' clicks. True: swallow it.
    bool message(UINT message, WPARAM wParam);
}
