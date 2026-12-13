// Reads scenarios on stdin and writes the engine's events. Used by tools/scripter/test/compare.js.
//   S                                   a fresh player
//   P root seed variation singer bass alto top tenor tempoSource bpm newSeed once startBar bowLength swell swellDepth
//     [mode phraseLength style suspensions chromatic ornaments passing picardy hemiola lockBass lockInner lockUpper
//      mutation wander poolSize changeEvery form timeFeel]     the generated modes; without them: Cold Song
//   B playing havePpq ppq hostBpm numSamples looping loopStart loopEnd
//   E                                   end of the scenario
// Output per scenario: one line per event "on beat channel note velocity" (on = 1 or 0), or for a control change
// "C beat channel controller value", then "E".
// New Seed: as the plugin does, the Seed control follows a few blocks after the player took it.

#include <baroque/Player.h>

#include <cstdio>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

int main()
{
    std::ios::sync_with_stdio (false);
    std::unique_ptr<baroque::Player> player;
    baroque::Settings s;
    std::vector<baroque::Event> events;
    std::string line;
    int pendingSeed = -1, wait = 0;
    bool seedWritten = false;
    int writtenSeed = 0;

    while (std::getline (std::cin, line))
    {
        std::istringstream in (line);
        std::string tag;
        in >> tag;
        if (tag == "S")
        {
            player = std::make_unique<baroque::Player>();
            s = {};
            pendingSeed = -1;
            seedWritten = false;
        }
        else if (tag == "P")
        {
            int singer = 1, p0 = 1, p1 = 1, p2 = 1, p3 = 1, fresh = 0, seed = 0;
            int once = 0;
            in >> s.rootPitch >> seed >> s.variation >> singer >> p0 >> p1 >> p2 >> p3 >> s.tempoSource >> s.bpm >> fresh
               >> once >> s.startBar >> s.bowLength >> s.swell >> s.swellDepth;
            s.once = once != 0;
            s.mode = 5;
            s.compose = {};
            int mode = 0;
            if (in >> mode)
            {
                auto& c = s.compose;
                int lb = 0, li = 0, lu = 0, wander = 0, form = 0;
                s.mode = mode;
                in >> c.phraseLength >> c.style >> c.suspensions >> c.chromatic >> c.ornaments >> c.passing >> c.picardy >> c.hemiola
                   >> lb >> li >> lu >> c.mutation >> wander >> c.poolSize >> c.changeEvery >> form >> c.timeFeel;
                c.lockBass = lb != 0; c.lockInner = li != 0; c.lockUpper = lu != 0; c.wander = wander != 0; c.form = form != 0;
            }
            s.seed = seedWritten ? writtenSeed : seed;   // after New Seed, the Seed control keeps the new value
            s.singer = singer != 0;
            s.part[0] = p0 != 0; s.part[1] = p1 != 0; s.part[2] = p2 != 0; s.part[3] = p3 != 0;
            s.newSeed = fresh != 0 && ! seedWritten;
        }
        else if (tag == "B")
        {
            int playing = 0, have = 0, n = 0, looping = 0;
            baroque::HostBlock h;
            in >> playing >> have >> h.ppq >> h.bpm >> n >> looping >> h.loopStart >> h.loopEnd;
            h.playing = playing != 0; h.havePpq = have != 0; h.looping = looping != 0;
            events.clear();
            player->process (48000.0, n, h, s, events);
            int last = 0;
            for (const auto& e : events)
            {
                if (e.offset < last || e.offset >= std::max (1, n)) { std::printf ("BADOFFSET %d %d %d\n", e.offset, last, n); return 1; }
                last = e.offset;
                if (e.controller >= 0) std::printf ("C %.9f %d %d %d\n", e.beat, e.channel, e.controller, e.velocity);
                else                   std::printf ("%d %.9f %d %d %d\n", e.on ? 1 : 0, e.beat, e.channel, e.note, e.velocity);
            }
            int seed = 0;
            if (player->takeNewSeed (seed)) { pendingSeed = seed; wait = 3; }
            if (pendingSeed >= 0 && --wait == 0)
            {
                s.seed = writtenSeed = pendingSeed;
                s.newSeed = false;
                seedWritten = true;
                pendingSeed = -1;
            }
        }
        else if (tag == "E")
            std::printf ("E\n");
    }
    return 0;
}
