#pragma once

// Object refs (ids) in a network game come from the server, 1000 at a time. When none is free, the game's
// allocation waits in a loop that calls the message pump, but the pump polls the connection only while it is told to
// wait for refs. A request made by the allocation itself does not tell it, so the reply is never read and the game
// hangs; a reply whose refs the world already uses is not followed by another request either. A savegame with tens
// of thousands of objects loaded by a hero with many items runs into both: the client hangs while it loads.
//
// The allocation also asks for more when fewer than 500 are free, and the frame's message pump waits for an asked
// reply while fewer than 500 are free: the same 500, so every request stopped the game for a round trip to the
// server (~250 ms online, a freeze every 1000 objects made). They are asked for at 2000 now: the reply comes while
// 1500 are left, and the pump waits only when they really run low.
namespace ObjectRefs
{
    // Redirects the allocation's call of the pump and raises its request limit (sacred.exe).
    void install();
}
