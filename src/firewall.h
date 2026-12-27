#pragma once
#include <string>

// What Windows' firewall says to a program others have to reach (the game server when hosting).
namespace Firewall
{
    enum class Verdict
    {
        Off,        // the firewall is off in the network the PC is in
        Allowed,
        Blocked,    // by a rule: the answer "Cancel" to Windows' question makes one
        NoRule,     // Windows asks when the program first listens
        Unknown,
    };
    Verdict check(const std::wstring& program);
}
