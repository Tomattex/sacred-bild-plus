#pragma once

// A critical hit flashes its target red every time, not only at the creature's first (also in the original game).
// The flash (856, FX_GENERIC) is made only while a list holds no entry of the creature's id and 856, which its making
// adds; the one removal, as an object of the type 788 or 856 ends, named 788 for both, so the entry stayed for the
// creature's whole life (and the list grew by one for each creature critically hit). It names the ending type now.
namespace CriticalFlash
{
    void install();
}
