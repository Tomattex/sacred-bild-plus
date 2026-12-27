#pragma once

#include <string>

// Mistakes in the scripts themselves (also in the original game), corrected in memory each time the game reads a function's
// code to run it: no file and no savegame is changed, and a running game gets them too.
//   - Quests: the logs of five lost quests, Captain Pigface and Arachnophobia; the smugglers' soldiers; the farmer Thomas;
//     two statues of power; two chests; the time to save the accused of Hedgenton.
//   - Voices: dialogues whose text has a recorded voice that nothing plays, the last fights' speeches, voices that read
//     another text; the places' remarks of the Dwarf and the Daemon.
// Single player games only.
namespace ScriptEdits
{
    void install();

    // Records of the compiled scripts, one after the other.
    using Code = std::string;
    // Runs records as the game runs a function's; false if it could not.
    bool run(const Code& code);

    // The bit of the variable "goodies" that says that Jacquaire has come to Braverock.
    constexpr int kJacquaireCame = 27;

    // Builds records: an operation and its arguments (a tag and its value each).
    Code record(unsigned op, const std::string& arguments = {});
    std::string number(int value);                          // tag 0Bh
    std::string text(const char* value, char tag = 1);      // a string, by default tag 01h
    std::string bit(char tag, int bit, const char* var);    // tag 49h: the variable's bit is set, 4Ah: it is not
}
