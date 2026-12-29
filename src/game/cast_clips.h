#pragma once

// Creatures move their arms as they cast. Each spell asks for a movement of its own, which many goblins, forest spirits and priestesses don't have,
// so they stood still while the spell came from them. They take the common one for spells now, or one of their blows: what the game
// itself does for the spells it has no movement noted for.
namespace CastClips
{
    void install();
}
