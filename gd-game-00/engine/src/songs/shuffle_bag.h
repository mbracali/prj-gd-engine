// SPDX-License-Identifier: LicenseRef-GDE-PolyForm-NC-1.0.0-plus-terms
// Guitar Dream Engine, https://github.com/mbracali/prj-gd-engine. See LICENSE and LICENSE-ADDITIONAL-TERMS.md.
#pragma once
// A shuffle bag: every item once per round in random order, a new round
// reshuffled, and never the same item twice in a row (when there are two or
// more). Items added mid-round join the current round.
#include <algorithm>
#include <random>
#include <vector>

namespace gd00 {

template <class T>
class ShuffleBag {
public:
    void add(const T& item) {
        if (std::find(all_.begin(), all_.end(), item) != all_.end()) return;
        all_.push_back(item);
        std::uniform_int_distribution<size_t> d(0, pending_.size());
        pending_.insert(pending_.begin() + std::ptrdiff_t(d(rng_)), item);
    }
    void remove(const T& item) {
        all_.erase(std::remove(all_.begin(), all_.end(), item), all_.end());
        pending_.erase(std::remove(pending_.begin(), pending_.end(), item), pending_.end());
    }
    bool contains(const T& item) const { return std::find(all_.begin(), all_.end(), item) != all_.end(); }
    size_t size() const { return all_.size(); }
    bool empty() const { return all_.empty(); }
    // The next item; `fallback` when the bag is empty.
    T next(const T& fallback = T()) {
        if (all_.empty()) return fallback;
        if (pending_.empty()) {
            pending_ = all_;
            std::shuffle(pending_.begin(), pending_.end(), rng_);
        }
        if (pending_.size() > 1 && hasLast_ && pending_.back() == last_) std::swap(pending_.back(), pending_.front());
        T v = pending_.back();
        pending_.pop_back();
        last_ = v;
        hasLast_ = true;
        return v;
    }
    // Marks `item` as just played (e.g. picked by hand) so it does not come next.
    void played(const T& item) {
        last_ = item;
        hasLast_ = true;
    }
    void seed(unsigned s) { rng_.seed(s); }

private:
    std::vector<T> all_, pending_;
    T last_{};
    bool hasLast_ = false;
    std::mt19937 rng_{std::random_device{}()};
};

}  // namespace gd00
