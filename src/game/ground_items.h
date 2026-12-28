#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace Sacred
{
    struct cUI_Manager;
    struct cObject;
}

// Items on the ground:
//   - The cursor over one shows its whole description, as in the backpack; the game shows its name only ([UI] GroundItems=0).
//   - The unique items and the parts of sets that lie in the part of the land that the hero has seen are dots on the area map as the
//     game's own of the creatures, orange and green ([UI] MapValuables=0).
namespace GroundItems
{
    void install();
    // Before the UI manager draws, in its UI scope (as EffectsBar::requestTooltip).
    void requestTooltip(Sacred::cUI_Manager* manager);

    // The game's tooltip with the descriptions of these items, one under the other, `first` over them.
    void show(Sacred::cUI_Manager* manager, Sacred::cObject* const* items, size_t count, int x, int y, std::wstring first = {});

    struct Valuable
    {
        float x, y;         // in cells
        uint32_t color;
    };
    // Looked for twice a second while somebody asks.
    const std::vector<Valuable>& valuables();
}
