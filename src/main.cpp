// ЛР № 4. Серии запусков сценариев динамического анализа.
// Использование:
//   paxos_sim [--scenario ID|all] [--runs N] [--seed S]
//   paxos_sim --trace ID SEED FILE      (трасса одного запуска)
#include <chrono>
#include <cstdio>
#include <exception>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "simulation.hpp"

namespace {

using paxos::Scenario;

std::vector<Scenario> scenarios() {
    std::vector<Scenario> v;
    // Нормальные
    v.push_back({.id = "N1", .description = "1 proposer, ideal network", .proposers = 1,
                 .maxRounds = 3, .expectChosenRate = 1.0});
    v.push_back({.id = "N2", .description = "2 proposers, ideal network", .maxRounds = 3});
    // Граничные
    v.push_back({.id = "B1", .description = "1 proposer, a3 crashed", .proposers = 1,
                 .crashed = {2}, .maxRounds = 3, .expectChosenRate = 1.0});
    v.push_back({.id = "B2", .description = "1 proposer, a2+a3 crashed (no quorum)",
                 .proposers = 1, .crashed = {1, 2}, .maxRounds = 3, .expectChosenRate = 0.0});
    v.push_back({.id = "B3", .description = "2 proposers, loss 0.3, dup 0.3, a3 crashed",
                 .crashed = {2}, .loss = 0.3, .dup = 0.3, .maxRounds = 4});
    // Провоцирующий: высокая конкуренция и плохая сеть
    v.push_back({.id = "S1", .description = "2 proposers, loss 0.2, dup 0.2, retry 0.1",
                 .loss = 0.2, .dup = 0.2, .retryProb = 0.1, .maxRounds = 4});
    // Контролируемые ошибочные модификации (сеть как в S1)
    auto mutated = [&v](const char* id, const char* d, paxos::Mutations m, bool safe) {
        v.push_back({.id = id, .description = d, .loss = 0.2, .dup = 0.2, .retryProb = 0.1,
                     .maxRounds = 4, .mut = m, .expectSafe = safe});
    };
    mutated("X1", "M1 shared ballot", {.sharedBallot = true}, true);
    mutated("X2", "M2 ignore votes", {.ignoreVotes = true}, false);
    mutated("X3", "M3 prepare >=", {.prepareGe = true}, true);
    mutated("X4", "M4 shared ballot + prepare >=", {.sharedBallot = true, .prepareGe = true}, false);
    mutated("X5", "D1 count duplicate replies", {.countDuplicates = true}, false);
    return v;
}

const Scenario* find(const std::vector<Scenario>& all, const std::string& id) noexcept {
    for (const auto& s : all)
        if (s.id == id) return &s;
    return nullptr;
}

// Параметры серии - одна структура: число запусков и зерно нельзя перепутать (D5).
struct SeriesParams {
    int runs = 0;
    unsigned seed0 = 1;
};

void series(const Scenario& sc, SeriesParams prm) {
    const int runs = prm.runs;
    int chosen = 0;
    int learned = 0;
    int unsafe = 0;
    long stepsSum = 0;
    long toChoiceSum = 0;
    std::size_t sent = 0;
    std::size_t lost = 0;
    std::size_t dup = 0;
    std::optional<unsigned> firstBad;  // D3: без сужения unsigned -> long
    std::string firstMsg;
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < runs; ++i) {
        const unsigned seed = prm.seed0 + static_cast<unsigned>(i);
        paxos::Simulation sim(sc, seed, nullptr);
        const auto r = sim.run();
        chosen += r.chosen ? 1 : 0;
        learned += r.learned ? 1 : 0;
        stepsSum += r.steps;
        if (r.stepsToChoice > 0) toChoiceSum += r.stepsToChoice;
        sent += r.sent;
        lost += r.lost;
        dup += r.duplicated;
        if (!r.violations.empty()) {
            ++unsafe;
            if (!firstBad) { firstBad = seed; firstMsg = r.violations.front(); }
        }
    }
    const double ms =
        std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    const double rate = static_cast<double>(chosen) / runs;
    const bool safeOk = (unsafe == 0) == sc.expectSafe;
    const bool liveOk = !sc.expectChosenRate || rate == *sc.expectChosenRate;
    std::cout << std::fixed << std::setprecision(4) << sc.id << ';' << sc.description << ';' << runs
              << ';' << rate << ';' << static_cast<double>(learned) / runs << ';'
              << static_cast<double>(stepsSum) / runs << ';'
              << (chosen > 0 ? static_cast<double>(toChoiceSum) / chosen : 0.0) << ';' << sent << ';'
              << lost << ';' << dup << ';' << unsafe << ';'
              << (firstBad ? std::to_string(*firstBad) + " " + firstMsg : "-") << ';'
              << (safeOk && liveOk ? "as model" : "MISMATCH") << ';' << std::setprecision(0) << ms
              << '\n';
}

int runMain(int argc, char** argv) {
    // D4: span вместо арифметики указателей
    const auto argvSpan = std::span(argv, static_cast<std::size_t>(argc)).subspan(1);
    const std::vector<std::string> args(argvSpan.begin(), argvSpan.end());
    const auto all = scenarios();
    std::string which = "all";
    int runs = 10000;
    unsigned seed = 1;
    for (std::size_t i = 0; i < args.size(); ++i) {
        if (args.at(i) == "--scenario" && i + 1 < args.size()) {
            which = args.at(++i);
        } else if (args.at(i) == "--runs" && i + 1 < args.size()) {
            runs = std::stoi(args.at(++i));
        } else if (args.at(i) == "--seed" && i + 1 < args.size()) {
            seed = static_cast<unsigned>(std::stoul(args.at(++i)));
        } else if (args.at(i) == "--trace" && i + 3 < args.size()) {
            const Scenario* sc = find(all, args.at(i + 1));
            if (sc == nullptr) { std::cerr << "unknown scenario\n"; return 2; }
            std::ofstream out(args.at(i + 3));
            paxos::Simulation sim(*sc, static_cast<unsigned>(std::stoul(args.at(i + 2))), &out);
            const auto r = sim.run();
            std::cout << "trace written, steps=" << r.steps << " violations=" << r.violations.size()
                      << '\n';
            return 0;
        } else {
            std::cerr << "bad argument: " << args.at(i) << '\n';
            return 2;
        }
    }
    std::cout << "id;description;runs;chosen_rate;learned_rate;avg_steps;avg_steps_to_choice;"
                 "sent;lost;duplicated;unsafe_runs;first_violation;verdict;time_ms\n";
    for (const auto& sc : all)
        if (which == "all" || which == sc.id) series(sc, {.runs = runs, .seed0 = seed});
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    try {
        return runMain(argc, argv);
    } catch (const std::exception& e) {
        std::ignore = std::fputs(e.what(), stderr);
        return 1;
    } catch (...) {
        return 1;
    }
}
