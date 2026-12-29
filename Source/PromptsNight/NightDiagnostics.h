#pragma once

class ANightPilot;
class ANightState;

// Local playtest log. Only pass fixed labels and game counters, never
// account data, request URLs, user text or an arbitrary engine log line.
namespace NightDiagnostics
{
    void Start();
    void Stop();
    void Event(const char* Label,int A=-1,int B=-1);
    void Observe(const ANightPilot& Pilot,const ANightState& Match);
    bool Reveal();
}
