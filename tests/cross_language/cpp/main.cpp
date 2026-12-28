#include "engine/AutoMixCore.h"
#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>

using namespace choom;

int main (int argc, char** argv)
{
    if (argc == 4 && std::string(argv[1]) == "--bench")
    {
        const std::string mode(argv[2]);
        const int iterations = std::max(1, std::atoi(argv[3]));
        double checksum = 0.0;
        const auto startTime = std::chrono::steady_clock::now();
        for (int i = 0; i < iterations; ++i)
        {
            const double beat = (i % 1000000) / 1000.0 - 8.0;
            const double master = 20.0 + ((i * 37) % 380000) / 1000.0;
            const double track = 20.0 + ((i * 53) % 380000) / 1000.0;
            if (mode == "nextbar")
                checksum += autoMixSecondsToNextOrJustCrossedBar(beat, master, 4, 0.15);
            else if (mode == "tempo")
            { const auto r = calculateAutoMixTempoMatch(master, track); checksum += (r.valid ? r.pitch : 0.0) + r.effectiveBpm * 0.0001; }
            else if (mode == "timing")
            { const auto r = calculateAutoMixTiming({1 + i % 32, 1 + (i * 7) % 32, 4}, 60.0 + ((i * 29) % 120000) / 1000.0, 60.0 + ((i * 31) % 120000) / 1000.0); checksum += r.outgoingSeconds * 0.001 + r.incomingSeconds * 0.001; }
            else if (mode == "handoff")
            { const auto r = makeAutoMixHandoffPlan(i % 2, i % 51 - 1, 50); checksum += r.nextIndex * 0.00001 + (r.hasNext ? 0.0001 : 0.0); }
            else if (mode == "envelope")
            { const double p = autoMixEnvelopeProgress((i % 1000) / 1000.0, 0.1 + (i % 3000) / 100.0); checksum += (autoMixOutgoingGain(p) + autoMixIncomingGain(p)) * 0.01; }
            else if (mode == "window")
            { const auto r = evaluateAutoMixTransitionWindow(0.5 + (i % 8000) / 100.0, beat, 60.0 + ((i * 17) % 120000) / 1000.0, 4, 0.15, 1.0 + (i % 3200) / 100.0); checksum += r.delaySeconds * 0.001 + r.scheduledOutSeconds * 0.001 + (r.canSchedule ? 0.0001 : 0.0); }
            else return 4;
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - startTime).count();
        std::cout << std::setprecision(17) << "BENCH " << mode << ' ' << iterations << ' ' << seconds << ' ' << checksum << std::endl;
        return 0;
    }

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
