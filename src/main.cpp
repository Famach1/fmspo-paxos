#include <cstddef>
#include <cstdio>
#include <exception>
#include <iostream>
#include <optional>
#include <random>
#include <stdexcept>
#include <tuple>
#include <vector>

// Номер попытки (ballot) - отдельный тип, чтобы его нельзя было перепутать
// со значением (S2, R1/R3). Допустимые номера: n >= 1 (S8).
struct Ballot {
    int n = 0;
    friend constexpr bool operator<(Ballot a, Ballot b) noexcept { return a.n < b.n; }
    friend constexpr bool operator>(Ballot a, Ballot b) noexcept { return b < a; }
    friend constexpr bool operator>=(Ballot a, Ballot b) noexcept { return !(a < b); }
};

struct Accepted { Ballot ballot; int value = 0; };
struct Promise  { bool ok = false; std::optional<Accepted> accepted; };   // S1

class Acceptor {
    Ballot maxBal_{};
    std::optional<Accepted> acc_;
public:
    Promise onPrepare(Ballot n) noexcept {                                 // S3
        if (n > maxBal_) { maxBal_ = n; return {true, acc_}; }
        return {false, std::nullopt};
    }
    bool onAccept(Ballot n, int v) noexcept {                              // S3
        if (n >= maxBal_) { maxBal_ = n; acc_ = Accepted{n, v}; return true; }
        return false;
    }
};

std::optional<int> propose(std::vector<Acceptor>& as, Ballot n, int myValue,
                           std::mt19937& rng, double loss) {
    if (n.n < 1) throw std::invalid_argument("ballot must be >= 1");                 // S8
    if (!(loss >= 0.0) || !(loss <= 1.0)) throw std::invalid_argument("loss not in [0,1]"); // S9
    std::bernoulli_distribution drop(loss);
    const std::size_t quorum = (as.size() / 2) + 1;                        // S4, S5, S6
    std::size_t promises = 0;
    std::optional<Accepted> best;
    for (auto& a : as) {
        if (drop(rng)) continue;
        const Promise p = a.onPrepare(n);
        if (!p.ok) continue;
        ++promises;
        if (p.accepted && (!best || p.accepted->ballot > best->ballot)) best = p.accepted;
    }
    if (promises < quorum) return std::nullopt;
    const int v = best ? best->value : myValue;
    std::size_t accepts = 0;
    for (auto& a : as)
        if (!drop(rng) && a.onAccept(n, v)) ++accepts;
    return accepts >= quorum ? std::optional<int>(v) : std::nullopt;
}

int main() {
    try {
        // Фиксированное зерно - осознанное решение для воспроизводимости (S10).
        constexpr unsigned kSeed = 42;
        std::mt19937 rng(kSeed); // NOLINT(cert-msc32-c,cert-msc51-cpp,bugprone-random-generator-seed)
        std::vector<Acceptor> as(3);
        const auto r1 = propose(as, Ballot{1}, 10, rng, 0.2);
        const auto r2 = propose(as, Ballot{2}, 20, rng, 0.2);
        std::cout << (r1 ? *r1 : -1) << ' ' << (r2 ? *r2 : -1) << '\n';
        return 0;
    } catch (const std::exception& e) {                                    // S7
        std::ignore = std::fputs(e.what(), stderr);
        return 1;
    } catch (...) {
        return 1;
    }
}
