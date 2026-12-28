#include "engine/AutoMixCore.h"
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

using namespace choom;

int main()
{
    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);
    std::cout << std::setprecision(17);
    std::string line;
    while (std::getline(std::cin, line))
    {
        if (line.empty()) continue;
        std::istringstream in(line);
        std::string op;
        in >> op;
        if (op == "nextbar")
        {
            double beat, bpm, tolerance; int beats;
            if (!(in >> beat >> bpm >> beats >> tolerance)) return 2;
            std::cout << autoMixSecondsToNextOrJustCrossedBar(beat, bpm, beats, tolerance) << '\n';
        }
        else if (op == "tempo")
        {
            double master, track;
            if (!(in >> master >> track)) return 2;
            const auto r = calculateAutoMixTempoMatch(master, track);
            std::cout << (r.valid ? 1 : 0) << ' ' << r.rangeIndex << ' ' << r.pitch << ' ' << r.effectiveBpm << '\n';
        }
        else if (op == "timing")
        {
            int outBars, inBars, beats; double outBpm, inBpm;
            if (!(in >> outBars >> inBars >> beats >> outBpm >> inBpm)) return 2;
            const auto r = calculateAutoMixTiming({outBars, inBars, beats}, outBpm, inBpm);
            std::cout << (r.valid ? 1 : 0) << ' ' << r.outgoingSeconds << ' ' << r.incomingSeconds << ' ' << r.overlapSeconds << '\n';
        }
        else if (op == "handoff")
        {
            int deck, current, size;
            if (!(in >> deck >> current >> size)) return 2;
            const auto r = makeAutoMixHandoffPlan(deck, current, size);
            std::cout << (r.valid ? 1 : 0) << ' ' << r.outgoingDeck << ' ' << r.incomingDeck << ' ' << r.nextIndex << ' ' << (r.hasNext ? 1 : 0) << '\n';
        }
        else if (op == "envelope")
        {
            double elapsed, duration;
            if (!(in >> elapsed >> duration)) return 2;
            const double p = autoMixEnvelopeProgress(elapsed, duration);
            std::cout << p << ' ' << autoMixOutgoingGain(p) << ' ' << autoMixIncomingGain(p) << '\n';
        }
        else if (op == "window")
        {
            double remaining, beat, bpm, lead, outSeconds; int beats;
            if (!(in >> remaining >> beat >> bpm >> beats >> lead >> outSeconds)) return 2;
            const auto w = evaluateAutoMixTransitionWindow(remaining, beat, bpm, beats, lead, outSeconds);
            const auto p = makeAutoMixSchedulePlan(w, outSeconds, remaining);
            std::cout << w.delaySeconds << ' ' << w.availableOutSeconds << ' '
                      << (w.shouldBegin ? 1 : 0) << ' ' << (w.canSchedule ? 1 : 0) << ' '
                      << w.scheduledOutSeconds << ' ' << p.delaySeconds << ' '
                      << p.outgoingSeconds << ' ' << (p.recoveredLateWindow ? 1 : 0) << ' '
                      << (p.valid ? 1 : 0) << '\n';
        }
        else return 3;
    }
    return 0;
}
