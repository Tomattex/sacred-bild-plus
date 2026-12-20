#pragma once

// The keys F1 to F6 of the inventory's spells page (also in the original game):
// - An F-key pressed again over the art that holds it took the label off but kept the hero's binding, so the key
//   still did nothing and the page's next showing put the label back. The binding goes with the label now.
// - The page's input, while its own input flag is off, took F1 to F4 alone, though the page labels six keys; it takes
//   F5 and F6 too now, as it does with the flag on. (The flag was not seen off in play: it stayed on with the
//   inventory closed or showing any of its pages, where F5 and F6 already worked.)
namespace ArtKeys
{
    void install();
}
