#include "app/PatternFile.h"
#include <cstdlib>
#include <iostream>

using namespace pulseform;
void check(bool ok, const char* message)
{
    if (!ok) { std::cerr << message << '\n'; std::exit(EXIT_FAILURE); }
}

int main()
{
    PatternDocument original { "Ten instruments", Pattern::afterHours() };
    original.pattern.setLoop(2, 32);
    original.pattern.tapeDrive = 36;
    original.pattern.tapeMix = 83;
    original.pattern.tapeHiss = -47;
    original.pattern.masterComp = true;
    original.pattern.effectsBypassed = true;
    original.pattern.reverbReturn = 47;
    original.pattern.reverbDecay = 3100;
    original.pattern.reverbBrightness = 81;
    original.pattern.stereoWidth = 340;
    original.pattern.delayDivision = 4;
    original.pattern.delayTone = 77;
    original.pattern.delayPingPong = false;
    for (auto& track : original.pattern.tracks) {
        track.setModule(Voice::kick);
        track.base[index(Parameter::instability)] = 63;
        track.base[index(Parameter::wobblePitch)] = 97;
        track.setLock(instabilitySpecs()[0], 63, 88);
        track.setLock(velocitySpec(), 63, 43);
        track.hits[63] = true;
        track.ratchets[63] = 7;
        track.ratchets[0] = 32;
        track.crusherOn = true;
        track.crusherAge = 61;
        track.crusherBits = 7;
        track.crusherRate = 8100;
        track.reverbSend = 53;
        track.pan = -42;
        track.setLock(panSpec(), 0, 0);
        track.setLock(panSpec(), 16, 99);
        track.setLock(crushSpec(), 16, 0);
        track.setLock(crushSpec(), 17, 94);
        track.setLock(reverbSendSpec(), 15, 87);
        track.setLock(delaySendSpec(), 16, 54);
        track.delaySend = 28;
        track.setLock(spec(Voice::kick).parameters.front(), 7, 72);
        track.base[index(Parameter::pitch)] = 78;
    }
    original.pattern.tracks[8].setModule(Voice::claves);
    original.pattern.tracks[8].setLock(delaySendSpec(), 16, 67);
    original.pattern.tracks[9].setModule(Voice::bass);
    PatternDocument loaded;
    check(parsePattern(patternJson(original), loaded).wasOk(), "Version 10 loads");
    check(patternJson(original) == patternJson(loaded), "Module assignments, tape hiss, ratchets, patches, hits and locks round-trip");
    check(loaded.pattern.effectsBypassed && loaded.pattern.masterComp
          && loaded.pattern.tracks[0].lockValue(Parameter::crush, 16) == 0
          && loaded.pattern.tracks[0].lockValue(Parameter::crush, 17) == 94,
          "FX bypass and Crush locks round-trip without changing the underlying effect settings");
    const juce::String legacy = R"({"version":1,"name":"Old demo","tracks":{"crash":{"steps":[true],"params":{"tone":3100},"locks":{"metal":{"63":82}}},"clap":{"steps":[false,true]}}})";
    check(parsePattern(legacy, loaded).wasOk(), "Original version 1 patterns still load");
    check(loaded.pattern.tracks[5].module == Voice::crash && loaded.pattern.tracks[2].module == Voice::clap,
          "Legacy tracks keep their original modules");
    check(loaded.pattern.tracks[5].base[index(Parameter::pitch)] == 451
          && loaded.pattern.tracks[2].base[index(Parameter::pitch)] == 1700,
          "Legacy clap and crash get the original pitch defaults");
    check(loaded.pattern.tracks[5].locks[63][index(Parameter::metal)] == 82
          && loaded.pattern.tapeMix == 0
          && loaded.pattern.tracks[5].base[index(Parameter::instability)] == 0,
          "Legacy locks survive and new effects default off");
    check(loaded.pattern.tapeHiss == -96 && !loaded.pattern.masterComp && loaded.pattern.tracks[5].ratchets[63] == 1,
          "Legacy patterns default to one hit and no hiss");
    check(parsePattern(R"({"version":2,"tracks":{"kick":{"module":"tom","steps":[true]}}})", loaded).wasOk(),
          "Previous preview version 2 still loads");
    check(loaded.pattern.tracks[0].module == Voice::tom && loaded.pattern.tracks[0].ratchets[0] == 1
          && loaded.pattern.tapeHiss == -96, "Version 2 keeps assigned modules and defaults new controls");
    check(loaded.pattern.loopStartBar == 0, "Older sessions start their loop at Bar 1");
    const auto before = patternJson(loaded);
    check(parsePattern(R"({"version":2,"tracks":{"kick":{"module":"unknown","steps":[true]}}})", loaded).failed(),
          "Unknown module is rejected");
    check(before == patternJson(loaded), "Failed import leaves the current pattern intact");
    check(parsePattern(R"({"version":99,"tracks":{}})", loaded).failed(), "Unknown version is rejected");
    check(parsePattern(R"({"version":2,"tapeDrive":999,"tapeMix":-9,"tracks":{"kick":{"module":"kick","steps":[true],"params":{"instability":999,"wobbleRate":-1}}}})", loaded).wasOk(),
          "Out-of-range values are accepted with clamping");
    check(loaded.pattern.tapeDrive == 36 && loaded.pattern.tapeMix == 0
          && loaded.pattern.tracks[0].base[index(Parameter::instability)] == 100
          && loaded.pattern.tracks[0].base[index(Parameter::wobbleRate)] == 1, "New fields are clamped");
    check(parsePattern(R"({"version":3,"tapeHiss":100,"tracks":{"kick":{"module":"kick","steps":[true],"ratchets":[0,999,"bad",3]}}})", loaded).wasOk(),
          "New ratchet data accepts clamped numeric values");
    const auto& repeats = loaded.pattern.tracks[0].ratchets;
    check(repeats[0] == 1 && repeats[1] == 32 && repeats[2] == 1 && repeats[3] == 3
          && repeats[63] == 1 && loaded.pattern.tapeHiss == -24, "Ratchet counts and hiss are bounded with safe defaults");
    check(parsePattern(R"({"version":4,"reverbDecay":99999,"reverbBrightness":-1,"tracks":{"kick":{"module":"snare","steps":[true],"crusherOn":true,"crusherBits":99,"crusherRate":0,"reverbSend":200}}})", loaded).wasOk(),
          "Effect values load with validation");
    check(loaded.pattern.reverbDecay == 6000 && loaded.pattern.reverbBrightness == 0
          && loaded.pattern.tracks[0].crusherBits == 16 && loaded.pattern.tracks[0].crusherRate == 2000
          && loaded.pattern.tracks[0].reverbSend == 100, "Effect ranges clamp safely");
    check(!loaded.pattern.tracks[1].crusherOn && loaded.pattern.tracks[1].reverbSend == 0,
          "Missing tracks preserve dry defaults");
    check(parsePattern(R"({"version":3,"tracks":{"kick":{"module":"kick","steps":[true],"params":{"wobbleRate":8},"locks":{"wobbleRate":{"63":120}}}}})", loaded).wasOk(),
          "Previous Instability rate representation loads");
    check(loaded.pattern.tracks[0].base[index(Parameter::wobbleRate)] == 80
          && loaded.pattern.tracks[0].locks[63][index(Parameter::wobbleRate)] == 1200,
          "Legacy base and locked LFO speeds are preserved in centihertz");
    check(loaded.pattern.tracks[0].pan == 0 && loaded.pattern.stereoWidth == 100,
          "Legacy sessions default to centered tracks and natural width");
    check(parsePattern(R"({"version":4,"tracks":{"tom":{"module":"tom","steps":[true],"params":{"pitch":100},"locks":{"pitch":{"0":125}}}}})", loaded).wasOk(),
          "Legacy tom and its pitch locks still load");
    auto& tom = loaded.pattern.tracks[7];
    check(tom.module == Voice::tom && tom.patchForStep(0)[index(Parameter::pitch)] == 125,
          "Loading a legacy pitch lock preserves its sound");
    tom.base[index(Parameter::pitch)] = 200;
    check(tom.patchForStep(0)[index(Parameter::pitch)] == 250,
          "Legacy pitch automation can be transposed after migration");
    check(parsePattern(R"({"version":7,"tracks":{"tom":{"module":"block","steps":[true]}}})", loaded).wasOk(),
          "Version 7 sessions still load");
    check(loaded.pattern.tracks[7].module == Voice::block && loaded.pattern.tracks[7].hits[0]
          && !loaded.pattern.tracks[8].hits[0] && !loaded.pattern.tracks[9].hits[0],
          "Earlier sessions retain track 8 and start with two empty tracks");
    check(parsePattern(patternJson(original), loaded).wasOk()
          && loaded.pattern.tracks[8].module == Voice::claves
          && loaded.pattern.tracks[8].hits[63] && loaded.pattern.tracks[9].hits[63]
          && loaded.pattern.tracks[8].lockValue(Parameter::delaySend, 16) == 67
          && loaded.pattern.tracks[0].lockValue(Parameter::pan, 16) == 99
          && loaded.pattern.tracks[0].lockValue(Parameter::reverbSend, 15) == 87
          && loaded.pattern.tracks[0].lockValue(Parameter::delaySend, 16) == 54
          && loaded.pattern.tracks.back().module == Voice::bass && loaded.pattern.tracks.back().pitchSnap,
          "Send and pan locks, sine bass, and pitch snap round trip");
    check(loaded.pattern.loopStartBar == 2 && loaded.pattern.length == 32,
          "A two-bar loop starting at Bar 3 round-trips");
    check(parsePattern(R"({"version":9,"length":32,"loopStartBar":4,"tracks":{"kick":{"module":"kick","steps":[true]}}})", loaded).wasOk()
          && loaded.pattern.loopStartBar == 2, "Imported loops are clamped to the available bars");
    check(!loaded.pattern.effectsBypassed && loaded.pattern.tracks[0].lockValue(Parameter::crush, 0) == unlocked,
          "Version 9 preserves normal effects playback and starts without Crush automation");
    std::cout << "Pattern migration, round-trip, validation and clamping passed.\n";
}
