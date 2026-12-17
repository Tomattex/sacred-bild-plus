#pragma once

// A savegame is put together in memory before it is written: cEngine::save makes a cFile_ram of 8 MB that grows in
// steps of 1 MB. Each step took a new block 1 MB larger and copied the save into it, without checking that it got
// one: late in a long game, with the game's 2 GB of addresses used up or in pieces, it didn't, and the game crashed
// while saving (a write to address 0; also in the original game). The savegame's addresses are now set aside when
// the game starts, and it grows there in place: no new block, no copy.
namespace SaveBuffer
{
    // Its own Detours transaction.
    void install();
}
