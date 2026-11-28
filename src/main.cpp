#include <iostream>
#include <optional>
#include <random>
#include <vector>

struct Accepted { int ballot; int value; };
struct Promise  { bool ok; std::optional<Accepted> accepted; };

class Acceptor {
    int maxBal_ = 0;
    std::optional<Accepted> acc_;
public:
    Promise onPrepare(int n) {
        if (n > maxBal_) { maxBal_ = n; return {true, acc_}; }
        return {false, std::nullopt};
    }
    bool onAccept(int n, int v) {
        if (n >= maxBal_) { maxBal_ = n; acc_ = Accepted{n, v}; return true; }
        return false;
    }
};

std::optional<int> propose(std::vector<Acceptor>& as, int n, int myValue,
                           std::mt19937& rng, double loss) {
    std::bernoulli_distribution drop(loss);
    int quorum = static_cast<int>(as.size()) / 2 + 1, promises = 0;
    std::optional<Accepted> best;
    for (auto& a : as) {
        if (drop(rng)) continue;
        Promise p = a.onPrepare(n);
        if (!p.ok) continue;
        ++promises;
        if (p.accepted && (!best || p.accepted->ballot > best->ballot)) best = p.accepted;
    }
    if (promises < quorum) return std::nullopt;
    int v = best ? best->value : myValue;
    int accepts = 0;
    for (auto& a : as)
        if (!drop(rng) && a.onAccept(n, v)) ++accepts;
    return accepts >= quorum ? std::optional<int>(v) : std::nullopt;
}

int main() {
    std::mt19937 rng(42);
    std::vector<Acceptor> as(3);
    auto r1 = propose(as, 1, 10, rng, 0.2);
    auto r2 = propose(as, 2, 20, rng, 0.2);
    std::cout << (r1 ? *r1 : -1) << ' ' << (r2 ? *r2 : -1) << '\n';
}
