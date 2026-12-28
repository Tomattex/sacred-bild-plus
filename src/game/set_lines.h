#pragma once

struct IDirect3DDevice7;

namespace Sacred
{
    struct cUI_Manager;
}

// The tooltip of the worn sets says what more of their pieces would give, and the effects of a set that the game tells nowhere. The
// panel of the hero's resistances counts the items that make the hidden bonus of one kind of resistance. Where the sets are higher than
// the screen, they stand beside each other.
namespace SetLines
{
    void install();
    // Right before the game draws its popups, in its UI scope.
    void drawColumns(Sacred::cUI_Manager* manager, IDirect3DDevice7* device);
}
