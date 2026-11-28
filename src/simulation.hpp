#pragma once
// ЛР № 4. Событийная имитация сети и наблюдение поведения (runtime-проверки P1-P4).
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <ostream>
#include <random>
#include <set>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "paxos.hpp"

namespace paxos {

enum class MsgType : std::uint8_t { Prepare, Promise, Accept, Accepted };

// Сообщение - элемент msgs модели. from/to - индексы участников.
struct Message {
    MsgType type = MsgType::Prepare;
    int from = 0;
    int to = 0;
    Ballot bal;
    int value = 0;
    std::optional<Accepted> prior;  // для Promise: последнее принятое предложение
};

[[nodiscard]] inline const char* name(MsgType t) noexcept {
    switch (t) {
        case MsgType::Prepare:  return "Prepare";
        case MsgType::Promise:  return "Promise";
        case MsgType::Accept:   return "Accept";
        case MsgType::Accepted: return "Accepted";
    }
    return "?";
}

// Сеть: потеря (loss), дублирование (dup), переупорядочение (случайный выбор
// доставляемого сообщения) - модель отказов R6.
class Network {
public:
    Network(double loss, double dup) noexcept : drop_(loss), dupl_(dup) {}

    void send(const Message& m, std::mt19937& rng) {
        ++sent_;
        if (drop_(rng)) { ++lost_; return; }
        inFlight_.push_back(m);
        if (dupl_(rng)) { inFlight_.push_back(m); ++duplicated_; }
    }
    [[nodiscard]] bool empty() const noexcept { return inFlight_.empty(); }
    Message takeRandom(std::mt19937& rng) {
        std::uniform_int_distribution<std::size_t> pick(0, inFlight_.size() - 1);
        const std::size_t i = pick(rng);
        Message m = inFlight_.at(i);
        inFlight_.at(i) = inFlight_.back();
        inFlight_.pop_back();
        return m;
    }

    [[nodiscard]] std::size_t sent() const noexcept { return sent_; }
    [[nodiscard]] std::size_t lost() const noexcept { return lost_; }
    [[nodiscard]] std::size_t duplicated() const noexcept { return duplicated_; }

private:
    std::size_t sent_ = 0;
    std::size_t lost_ = 0;
    std::size_t duplicated_ = 0;
    std::bernoulli_distribution drop_;
    std::bernoulli_distribution dupl_;
    std::vector<Message> inFlight_;
};

// Монитор: независимое от предлагающих вычисление chosen и проверка P1-P4
// после каждого шага (runtime assertions). Не влияет на ход алгоритма.
class Monitor {
public:
    explicit Monitor(std::size_t quorum) : quorum_(quorum) {}

    void onProposed(int v) { proposed_.insert(v); }

    // P2: для каждого номера не более одного значения в Accept(n, v)
    void onAcceptSent(Ballot b, int v, long step) {
        const auto [it, inserted] = acceptValue_.emplace(b.n, v);
        if (!inserted && it->second != v)
            fail(step, "P2", "Accept(" + std::to_string(b.n) + ") with values " +
                                 std::to_string(it->second) + " and " + std::to_string(v));
    }

    void onAccepted(int acceptor, Ballot b, int v, long step) {
        auto& voters = votes_[{b.n, v}];
        voters.insert(acceptor);
        if (voters.size() >= quorum_ && chosen_.insert(v).second) {
            if (chosen_.size() > 1) fail(step, "P3", "chosen = " + chosenStr());       // Agreement
            if (!proposed_.contains(v)) fail(step, "P4", "value not proposed");      // Validity
        }
    }

    // P1: принятый номер не превосходит обещанного
    void checkAcceptor(int id, const Acceptor& a, long step) {
        if (a.accepted() && a.accepted()->ballot > a.maxBal())
            fail(step, "P1", "acceptor " + std::to_string(id));
    }

    [[nodiscard]] const std::set<int>& chosen() const noexcept { return chosen_; }
    [[nodiscard]] bool violated() const noexcept { return !violations_.empty(); }
    [[nodiscard]] const std::vector<std::string>& violations() const noexcept { return violations_; }

private:
    void fail(long step, const std::string& prop, const std::string& what) {
        violations_.push_back(prop + " at step " + std::to_string(step) + ": " + what);
    }
    [[nodiscard]] std::string chosenStr() const {
        std::string s = "{";
        for (const int v : chosen_) s += (s.size() > 1 ? "," : "") + std::to_string(v);
        return s + "}";
    }

    std::size_t quorum_;
    std::set<int> proposed_;
    std::map<int, int> acceptValue_;
    std::map<std::pair<int, int>, std::set<int>> votes_;
    std::set<int> chosen_;
    std::vector<std::string> violations_;
};

struct Scenario {
    std::string id;
    std::string description;
    int acceptors = 3;
    int proposers = 2;
    std::set<int> crashed;        // индексы отказавших акцепторов (crash-stop с начала)
    double loss = 0.0;
    double dup = 0.0;
    double retryProb = 0.02;      // вероятность тайм-аута предлагающего на шаге
    int maxRounds = 2;
    long maxSteps = 2000;
    Mutations mut;
    // Ожидания из модели (ЛР № 3)
    bool expectSafe = true;       // P1-P4 должны выполняться
    std::optional<double> expectChosenRate;  // ожидаемая доля выбора, если известна
};

struct RunResult {
    bool chosen = false;
    bool learned = false;       // хотя бы один предлагающий узнал о выборе
    long steps = 0;
    long stepsToChoice = -1;
    std::size_t sent = 0, lost = 0, duplicated = 0, toCrashed = 0;
    std::vector<std::string> violations;
};

class Simulation {
public:
    Simulation(const Scenario& sc, unsigned seed, std::ostream* trace)
        : sc_(sc), rng_(seed), net_(sc.loss, sc.dup),
          quorum_((static_cast<std::size_t>(sc.acceptors) / 2) + 1), mon_(quorum_), trace_(trace) {
        for (int a = 0; a < sc.acceptors; ++a) acceptors_.emplace_back(sc.mut.prepareGe);
        for (int p = 0; p < sc.proposers; ++p)
            proposers_.emplace_back(p, sc.proposers, 10 * (p + 1), sc.maxRounds, sc.mut);
    }

    RunResult run() {
        RunResult r;
        std::bernoulli_distribution timeout(sc_.retryProb);
        for (step_ = 1; step_ <= sc_.maxSteps && !mon_.violated(); ++step_) {
            std::vector<std::size_t> ready;
            for (std::size_t i = 0; i < proposers_.size(); ++i)
                if (proposers_.at(i).canStart()) ready.push_back(i);
            const bool noneStarted = std::all_of(proposers_.begin(), proposers_.end(),
                                                 [](const Proposer& p) noexcept { return p.rounds() == 0; });
            const bool mustStart = net_.empty() || noneStarted;
            if (!ready.empty() && (mustStart || timeout(rng_))) {
                std::uniform_int_distribution<std::size_t> pick(0, ready.size() - 1);
                start(proposers_.at(ready.at(pick(rng_))));
            } else if (!net_.empty()) {
                deliver(net_.takeRandom(rng_));
            } else {
                break;  // сеть пуста и никто не может начать попытку - останов
            }
            for (std::size_t a = 0; a < acceptors_.size(); ++a)
                mon_.checkAcceptor(static_cast<int>(a), acceptors_.at(a), step_);
            if (r.stepsToChoice < 0 && !mon_.chosen().empty()) r.stepsToChoice = step_;
        }
        r.steps = step_ - 1;
        r.chosen = !mon_.chosen().empty();
        for (const auto& p : proposers_) r.learned = r.learned || p.decided();
        r.sent = net_.sent(); r.lost = net_.lost(); r.duplicated = net_.duplicated(); r.toCrashed = toCrashed_;
        r.violations = mon_.violations();
        if (trace_ != nullptr) {
            *trace_ << "END steps=" << r.steps << " chosen=" << r.chosen << " violations="
                    << r.violations.size() << '\n';
            for (const auto& v : r.violations) *trace_ << "VIOLATION " << v << '\n';
        }
        return r;
    }

private:
    void start(Proposer& p) {
        const Ballot b = p.startRound();
        mon_.onProposed(p.myValue());
        for (int a = 0; a < sc_.acceptors; ++a)
            net_.send(Message{MsgType::Prepare, p.id(), a, b, 0, std::nullopt}, rng_);
        log("START p" + std::to_string(p.id() + 1) + " b=" + std::to_string(b.n));
    }

    // Журнал пишется после обработки: в строке - состояние акцепторов после события.
    void deliver(const Message& m) {
        const bool toAcceptor = m.type == MsgType::Prepare || m.type == MsgType::Accept;
        if (toAcceptor && sc_.crashed.contains(m.to)) { ++toCrashed_; log("DROP-CRASHED " + str(m)); return; }
        std::string ev = "DELIVER " + str(m);
        handle(m, ev);
        log(ev);
    }

    void handle(const Message& m, std::string& ev) {
        switch (m.type) {
            case MsgType::Prepare: {
                const auto r = acceptors_.at(idx(m.to)).onPrepare(m.bal);
                if (r.ok) net_.send(Message{MsgType::Promise, m.to, m.from, m.bal, 0, r.accepted}, rng_);
                break;
            }
            case MsgType::Promise: {
                auto& p = proposers_.at(idx(m.to));
                const auto v = p.onPromise(m.from, m.bal, m.prior, quorum_);
                if (v) {
                    mon_.onAcceptSent(m.bal, *v, step_);
                    ev += " => PHASE2 Accept(" + std::to_string(m.bal.n) + "," + std::to_string(*v) + ")";
                    for (int a = 0; a < sc_.acceptors; ++a)
                        net_.send(Message{MsgType::Accept, p.id(), a, m.bal, *v, std::nullopt}, rng_);
                }
                break;
            }
            case MsgType::Accept: {
                if (acceptors_.at(idx(m.to)).onAccept(m.bal, m.value)) {
                    const std::size_t before = mon_.chosen().size();
                    mon_.onAccepted(m.to, m.bal, m.value, step_);
                    if (mon_.chosen().size() > before) ev += " => CHOSEN " + std::to_string(m.value);
                    net_.send(Message{MsgType::Accepted, m.to, m.from, m.bal, m.value, std::nullopt}, rng_);
                }
                break;
            }
            case MsgType::Accepted:
                if (proposers_.at(idx(m.to)).onAccepted(m.from, m.bal, quorum_)) ev += " => LEARNED";
                break;
        }
    }

    static constexpr std::size_t idx(int i) noexcept { return static_cast<std::size_t>(i); }
    static std::string str(const Message& m) {
        const bool fromAcc = m.type == MsgType::Promise || m.type == MsgType::Accepted;
        std::string s = std::string(name(m.type)) + ' ' + (fromAcc ? "a" : "p") + std::to_string(m.from + 1) +
                        "->" + (fromAcc ? "p" : "a") + std::to_string(m.to + 1) + " b=" + std::to_string(m.bal.n);
        if (m.type == MsgType::Accept || m.type == MsgType::Accepted) s += " v=" + std::to_string(m.value);
        if (m.prior) s += " prior=(" + std::to_string(m.prior->ballot.n) + "," + std::to_string(m.prior->value) + ")";
        return s;
    }
    void log(const std::string& event) {
        if (trace_ == nullptr) return;
        *trace_ << step_ << ' ' << event << " |";
        for (std::size_t a = 0; a < acceptors_.size(); ++a) {
            const auto& acc = acceptors_.at(a);
            *trace_ << " a" << a + 1 << ":" << acc.maxBal().n;
            if (acc.accepted()) *trace_ << "/(" << acc.accepted()->ballot.n << "," << acc.accepted()->value << ")";
        }
        *trace_ << '\n';
    }

    Scenario sc_;  // копия: время жизни не зависит от вызывающего (D8)
    std::mt19937 rng_;
    Network net_;
    std::size_t quorum_;
    Monitor mon_;
    std::ostream* trace_;
    std::vector<Acceptor> acceptors_;
    std::vector<Proposer> proposers_;
    long step_ = 0;
    std::size_t toCrashed_ = 0;
};

}  // namespace paxos
