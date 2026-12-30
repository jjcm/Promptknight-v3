"""Offline, out-of-order HTTP completions for the shipping PartyAction method."""
from pathlib import Path
import os
import subprocess
import tempfile

source = (Path(__file__).resolve().parents[2] / "Source/PromptsNight/NightOnline.cpp").read_text()
start = source.index("void UNightOnline::PartyAction(")
method = source[start:source.index("\n}", start) + 2]

# Compile the actual callback. Stub only its dependencies and hold replies until
# the test delivers them. A stale social response can reserve its match in a lobby.
fixture = r'''
#include <cassert>
#include <functional>
#include <string>
#include <vector>
#define UE_BUILD_SHIPPING 1
#define TEXT(x) x
struct FString : std::string {
    using std::string::string;
    bool IsEmpty() const { return empty(); }
    void Reset() { clear(); }
};
struct FNightReply {
    FString Data;
    bool Good() const { return !Data.empty(); }
    FString Error() const { return "error"; }
};
struct UNightOnline {
    FString LaunchId, MatchId, LastError, Selected;
    UNightOnline *Book = this;
    int Snapshot = 0, Applied = 0, Failures = 0;
    double NextSocial = 1.;
    bool Requesting = false, ReadyToHost = false;
    bool SignedIn() const { return true; }
    bool CanPlay() const { return MatchId.empty() && !Requesting; }
    UNightOnline* New() { return this; }
    void SetStringField(const char*, FString) {}
    void SetBoolField(const char*, bool) {}
    struct Player {
        bool IsValid() const { return false; }
        Player* operator->() { return this; }
        void Toast(const char*) {}
    } Pilot;
    void Failed(FString) { ++Failures; }
    void Error(FString Message) { LastError = Message; }
    void ReceiveSocial(FString Id) {
        ++Applied;
        if (MatchId.empty()) MatchId = Id;
    }
    using Done = std::function<void(const FNightReply&)>;
    std::vector<Done> Requests;
    void Call(std::string, UNightOnline*, Done Callback) { Requests.push_back(Callback); }
    void PartyAction(FString, FString = {}, bool = false);
};
'''

cases = r'''
int main() {
    for (auto action : {"hosting", "retire"})
    for (auto response : {"old", ""})
    for (int when = 0; when < 4; ++when) {
        UNightOnline net;
        for (int round = 0; round < 1000; ++round) {
            net.MatchId = "old";
            net.PartyAction(action);
            net.PartyAction("finish"); // EndSession can preempt a pending request.
            net.MatchId.Reset();
            net.ReadyToHost = false;
            assert(net.Requests.size() == 2);
            auto late = net.Requests[0];
            if (when == 0) late({response});
            assert(net.Requesting);
            net.Requests[1]({"finished"});
            assert(!net.Requesting && net.MatchId.empty());
            if (when == 1) late({response});
            assert(net.CanPlay());
            net.PartyAction("queue");
            if (when == 2) late({response});
            assert(net.Requesting && net.MatchId.empty());
            net.Requests[2]({"new"});
            if (when == 3) late({response});
            assert(!net.ReadyToHost && net.MatchId == "new" && !net.Requesting);
            assert(net.Applied == round+1 && !net.Failures && net.LastError.empty());
            net.Requests.clear();
        }
    }
    UNightOnline host;
    host.MatchId = "active";
    host.PartyAction("hosting");
    host.Requests[0]({""});
    assert(host.Failures == 1 && !host.Requesting && !host.ReadyToHost);
    host.PartyAction("hosting");
    host.Requests[1]({"active"});
    assert(host.ReadyToHost && host.Applied == 1 && !host.Requesting);
}
'''

with tempfile.TemporaryDirectory() as tmp:
    binary = Path(tmp) / "test-party"
    subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-x", "c++", "-", "-o", binary],
                   input=fixture + method + cases, text=True, check=True)
    subprocess.run([binary], check=True)
print("16,000 departure and requeue cycles plus current host failure and success passed")
