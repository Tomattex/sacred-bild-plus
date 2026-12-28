#pragma once

// [UI] ArtTimers: the taskbar's combat art slots (keys 6-0) show the seconds an art, spell or combo still needs to
// regenerate over its greyed icon. While a combo runs, four dots on its slot tell which step the hero makes.
namespace ArtTimers
{
    // Call inside a Patch transaction.
    void install();
}
