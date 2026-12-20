#pragma once

// Quitting after creatures had died could hang the game or crash it on the way out (also in the original game): the
// heap broke inside Granny's teardown, which the end runs right after it freed the models' cache. Granny is no longer
// taken down at the end; the process's exit frees its memory.
namespace ExitGranny
{
    void install();
}
