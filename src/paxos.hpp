#pragma once
// ЛР № 4. Реализация однократного Paxos, уточненная по результатам ЛР № 3.
// Соответствие модели Paxos.tla - см. таблицу 2 отчета.
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <set>

namespace paxos {

// Номер попытки (S2). Допустимые номера: n >= 1 (S8).
struct Ballot {
    int n = 0;
    friend constexpr auto operator<=>(Ballot, Ballot) noexcept = default;
};

struct Accepted { Ballot ballot; int value = 0; };

// Контролируемые ошибочные модификации - только для провоцирующих сценариев.
// В рабочей конфигурации все флаги выключены. Имена совпадают с Mutation в TLA+.
struct Mutations {
    bool sharedBallot = false;     // M1: номер не зависит от id предлагающего (нарушение R1)
    bool ignoreVotes = false;      // M2: в фазе 2 всегда собственное значение (нарушение R3)
    bool prepareGe = false;        // M3: onPrepare с >= вместо >
    bool countDuplicates = false;  // D1: подсчет ответов, а не различных акцепторов (как в baseline)
};

// Уникальный номер попытки (R1, вывод ЛР № 3): p_id использует номера
// id+1, id+1+P, id+1+2P, ...  При P = 2: p1 - нечетные, p2 - четные (Parity в TLA+).
[[nodiscard]] constexpr Ballot makeBallot(int round, int proposerId, int nProposers,
                                          bool shared) noexcept {
    return shared ? Ballot{round + 1} : Ballot{(round * nProposers) + proposerId + 1};
}

// Акцептор - переменные maxBal, maxVBal, maxVal модели.
class Acceptor {
public:
    struct PromiseResult { bool ok = false; std::optional<Accepted> accepted; };

    explicit Acceptor(bool prepareGe = false) noexcept : prepareGe_(prepareGe) {}

    // Phase1b. Строгое сравнение обязательно (вывод ЛР № 3, M4).
    PromiseResult onPrepare(Ballot n) noexcept {
        const bool ok = prepareGe_ ? (n >= maxBal_) : (n > maxBal_);
        if (ok) { maxBal_ = n; return {true, acc_}; }
        return {false, std::nullopt};
    }
    // Phase2b.
    bool onAccept(Ballot n, int v) noexcept {
        if (n >= maxBal_) { maxBal_ = n; acc_ = Accepted{n, v}; return true; }
        return false;
    }
    [[nodiscard]] Ballot maxBal() const noexcept { return maxBal_; }
    [[nodiscard]] const std::optional<Accepted>& accepted() const noexcept { return acc_; }

private:
    Ballot maxBal_{};
    std::optional<Accepted> acc_;
    bool prepareGe_ = false;
};

// Предлагающий: Phase1a, Phase2a модели и учет Accepted (learner).
class Proposer {
public:
    // Не noexcept: члены std::set могут выделять память (D2, ЛР № 4).
    Proposer(int id, int nProposers, int myValue, int maxRounds, Mutations m)
        : id_(id), nProposers_(nProposers), myValue_(myValue), maxRounds_(maxRounds), mut_(m) {}

    [[nodiscard]] bool canStart() const noexcept { return !decided_ && round_ + 1 < maxRounds_; }

    // Phase1a: новая попытка с новым номером; прежние ответы сбрасываются.
    Ballot startRound() noexcept {
        ++round_;
        cur_ = makeBallot(round_, id_, nProposers_, mut_.sharedBallot);
        promisedBy_.clear(); acceptedBy_.clear();
        promiseCount_ = 0; acceptedCount_ = 0;
        best_.reset(); sentAccept_ = false;
        return cur_;
    }

    // Promise, адресованный этому предлагающему (поле to в модели).
    // Возвращает значение для Accept, если кворум достигнут впервые (Phase2a).
    std::optional<int> onPromise(int acceptor, Ballot b, const std::optional<Accepted>& prior,
                                 std::size_t quorum) {
        if (b != cur_ || sentAccept_) return std::nullopt;            // устаревший ответ
        const bool fresh = promisedBy_.insert(acceptor).second;
        if (!fresh && !mut_.countDuplicates) return std::nullopt;     // дубликат (R6)
        ++promiseCount_;
        if (prior && (!best_ || prior->ballot > best_->ballot)) best_ = prior;
        const std::size_t have = mut_.countDuplicates ? promiseCount_ : promisedBy_.size();
        if (have < quorum) return std::nullopt;
        sentAccept_ = true;
        return (best_ && !mut_.ignoreVotes) ? best_->value : myValue_;  // R3
    }

    // Accepted для текущего номера; true - предлагающий узнал о выборе.
    bool onAccepted(int acceptor, Ballot b, std::size_t quorum) {
        if (b != cur_ || decided_) return false;
        const bool fresh = acceptedBy_.insert(acceptor).second;
        if (!fresh && !mut_.countDuplicates) return false;
        ++acceptedCount_;
        const std::size_t have = mut_.countDuplicates ? acceptedCount_ : acceptedBy_.size();
        decided_ = have >= quorum;
        return decided_;
    }

    [[nodiscard]] int id() const noexcept { return id_; }
    [[nodiscard]] int myValue() const noexcept { return myValue_; }
    [[nodiscard]] Ballot ballot() const noexcept { return cur_; }
    [[nodiscard]] bool decided() const noexcept { return decided_; }
    [[nodiscard]] int rounds() const noexcept { return round_ + 1; }

private:
    int id_;
    int nProposers_;
    int myValue_;
    int maxRounds_;
    Mutations mut_;
    int round_ = -1;
    Ballot cur_{};
    std::set<int> promisedBy_;
    std::set<int> acceptedBy_;
    std::size_t promiseCount_ = 0;
    std::size_t acceptedCount_ = 0;
    std::optional<Accepted> best_;
    bool sentAccept_ = false;
    bool decided_ = false;
};

}  // namespace paxos
