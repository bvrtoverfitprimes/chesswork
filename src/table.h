#pragma once

#include "board.h"

#include <cstdlib>
#include <new>
#include <vector>

constexpr int maxPly = 200;

constexpr int unit = 3;
constexpr int winning = 1500;
constexpr int mate = 31000;
constexpr int mateRange = mate - maxPly;
constexpr int infinity = 32000;
constexpr int unknown = 32001;

constexpr int points(int hundredths) { return hundredths * unit; }
constexpr int part(int whole, int share) { return whole * share >> 6; }
constexpr int fading(int count, int half) { return 1024 * 16 * count / (16 * count + half); }
constexpr bool decided(int score) { return std::abs(score) >= mateRange; }

enum Bound : std::uint8_t { None, Upper, Lower, Exact };

struct CachedScore {
    std::uint64_t key = 0;
    int score = 0;
};

struct Entry {
    static constexpr int ages = 8;

    std::uint16_t name = 0;
    Move move = noMove;
    std::int16_t score = 0;
    std::int16_t eval = 0;
    std::uint8_t height = 0;
    std::uint8_t bound : 2 = None;
    std::uint8_t doubt : 3 = 0;
    std::uint8_t age : 3 = 0;

    int lag(int now) const { return (now - age) & (ages - 1); }
    int worth(int now) const { return merit(height, Bound(bound)) - 6 * lag(now); }

    static int merit(int depth, Bound bound) {
        return bound == None ? 0 : 4 + depth + 3 * (bound == Exact);
    }
};

struct alignas(64) Bucket {
    Entry entries[6];
};

struct alignas(4096) Page {
    static constexpr int scores = 64;
    static constexpr int buckets = (4096 - scores * int(sizeof(CachedScore))) / int(sizeof(Bucket));

    Bucket list[buckets];
    CachedScore known[scores];

    Bucket& bucketOf(std::uint64_t key) { return list[(key >> 48) * buckets >> 16]; }
    CachedScore& scoreOf(std::uint64_t key) { return known[(key >> 32 & 0xffff) * scores >> 16]; }
};

static_assert(sizeof(Entry) == 10);
static_assert(sizeof(Page) == 4096);

extern Page* pages;
extern std::size_t pageMask;

struct Memo {
    Entry* place = nullptr;
    std::uint16_t name = 0;
    bool known = false;
    Move move = noMove;
    int score = unknown;
    int eval = unknown;
    int depth = 0;
    int doubt = 0;
    Bound bound = None;

    bool rated() const { return known && !decided(score); }
    bool proves(int limit) const { return bound & (score >= limit ? Lower : Upper); }
};

constexpr int scoreToTable(int score, int ply) {
    return !decided(score) ? score : score > 0 ? score + ply : score - ply;
}

constexpr int scoreFromTable(std::int16_t score, int ply) {
    return !decided(score) ? score : score > 0 ? score - ply : score + ply;
}

class Table {
public:
    void resize(int megabytes) {
        std::vector<Page>().swap(list);
        std::size_t size = std::bit_floor((std::size_t(megabytes) << 20) / sizeof(Page));
        while (list.empty()) {
            try {
                list.resize(size);
            }
            catch (const std::bad_alloc&) {}
            size /= 2;
        }
        pages = list.data();
        pageMask = list.size() - 1;
    }

    void clear() {
        std::fill(list.begin(), list.end(), Page{});
        age = 0;
    }

    void grow() { age = (age + 1) % Entry::ages; }

    static void fetch(std::uint64_t key) {
        Page& page = pages[key & pageMask];
        __builtin_prefetch(&page.bucketOf(key));
        __builtin_prefetch(&page.scoreOf(key));
    }

    Memo find(std::uint64_t key, int ply) const {
        Memo memo;
        memo.name = std::uint16_t(key >> 32);
        auto& entries = pages[key & pageMask].bucketOf(key).entries;
        for (Entry& entry : entries) {
            if (entry.name == memo.name && entry.bound != None) {
                memo.place = &entry;
                memo.known = true;
                memo.doubt = entry.doubt;
                memo.move = entry.move;
                memo.eval = entry.eval;
                memo.depth = entry.height;
                memo.bound = Bound(entry.bound);
                memo.score = scoreFromTable(entry.score, ply);
                return memo;
            }
        }

        int least = INT32_MAX;
        for (Entry& entry : entries) {
            const int worth = entry.worth(age);
            if (worth < least) {
                least = worth;
                memo.place = &entry;
            }
        }
        return memo;
    }

    void save(const Memo& memo, int score, int doubt, Bound bound, int depth, Move move, int eval, int ply) const {
        Entry& entry = *memo.place;
        if (memo.known && 2 * entry.worth(age) > 3 * Entry::merit(depth, bound)) return;
        entry.name = memo.name;
        entry.move = move;
        entry.score = std::int16_t(!decided(score) ? score : score > 0 ? score + ply : score - ply);
        entry.eval = std::int16_t(eval);
        entry.height = std::uint8_t(depth);
        entry.bound = bound;
        entry.doubt = std::uint8_t(doubt);
        entry.age = std::uint8_t(age);
    }

private:
    std::vector<Page> list;
    int age = 0;
};
