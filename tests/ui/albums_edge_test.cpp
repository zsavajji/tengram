// Albums::find edge cases (empty, one row, runs next to each other, every breaker): run with tests/ui/run.sh
// uses: Albums.cpp
#include "Albums.h"

#include <assert.h>
#include <stdio.h>

static Albums::Row row(int kind, const char *album, bool deleted = false, bool spoiler = false)
{
    Albums::Row r;
    r.kind = kind;
    r.deleted = deleted;
    r.spoiler = spoiler;
    r.album = album;
    return r;
}

typedef std::vector<Albums::Row> Rows;

static bool is(const std::vector<Albums::Run> &runs, size_t i, int start, int count)
{
    return runs.size() > i && runs[i].start == start && runs[i].count == count;
}

int main()
{
    assert(Albums::find(Rows()).empty());
    assert(Albums::find(Rows(1, row(1, "1"))).empty());                    // one row is no album
    assert(Albums::find(Rows(2, row(1, ""))).empty());                     // no album id
    // Two albums back to back are two runs; the same id after a gap is another run.
    Rows r;
    r.push_back(row(1, "a")); r.push_back(row(1, "a")); r.push_back(row(1, "b")); r.push_back(row(1, "b"));
    std::vector<Albums::Run> runs = Albums::find(r);
    assert(runs.size() == 2 && is(runs, 0, 0, 2) && is(runs, 1, 2, 2));
    r.clear();
    r.push_back(row(1, "a")); r.push_back(row(1, "a")); r.push_back(row(1, "")); r.push_back(row(1, "a")); r.push_back(row(1, "a"));
    runs = Albums::find(r);
    assert(runs.size() == 2 && is(runs, 0, 0, 2) && is(runs, 1, 3, 2));
    // The same id apart is no run; alternating ids make none.
    r.clear();
    r.push_back(row(1, "a")); r.push_back(row(1, "b")); r.push_back(row(1, "a")); r.push_back(row(1, "b"));
    assert(Albums::find(r).empty());
    // A long run, at the start and at the end of the rows.
    r.assign(10, row(2, "v"));
    runs = Albums::find(r);
    assert(runs.size() == 1 && is(runs, 0, 0, 10));
    r.insert(r.begin(), row(0, ""));
    r.push_back(row(0, ""));
    runs = Albums::find(r);
    assert(runs.size() == 1 && is(runs, 0, 1, 10));
    // Kinds: pictures (1, 2) and files (4, 8) group among themselves; nothing else does, even with an album id.
    const int kinds[] = { 0, 3, 5, 6, 7, 9, 10, 11, 12, 13, 14, -1, 99 };
    for (unsigned k = 0; k < sizeof kinds / sizeof *kinds; ++k)
        assert(Albums::find(Rows(3, row(kinds[k], "a"))).empty());
    assert(is(Albums::find(Rows(2, row(2, "a"))), 0, 0, 2));                  // two videos
    assert(is(Albums::find(Rows(2, row(8, "a"))), 0, 0, 2));                  // two audio files
    r.clear();
    r.push_back(row(1, "a")); r.push_back(row(2, "a")); r.push_back(row(4, "a")); r.push_back(row(8, "a"));
    runs = Albums::find(r);                                                   // a mixed id splits where the family changes
    assert(runs.size() == 2 && is(runs, 0, 0, 2) && is(runs, 1, 2, 2));
    r.clear();
    r.push_back(row(1, "a")); r.push_back(row(4, "a")); r.push_back(row(1, "a"));
    assert(Albums::find(r).empty());
    r.clear();
    r.push_back(row(1, "a")); r.push_back(row(1, "a")); r.push_back(row(5, "a")); r.push_back(row(1, "a")); r.push_back(row(1, "a"));
    runs = Albums::find(r);                                                   // a sticker in the middle breaks it
    assert(runs.size() == 2 && is(runs, 0, 0, 2) && is(runs, 1, 3, 2));
    // Deleted and spoiler rows are never in a run and break it.
    r.clear();
    r.push_back(row(1, "a", true)); r.push_back(row(1, "a")); r.push_back(row(1, "a"));
    runs = Albums::find(r);
    assert(runs.size() == 1 && is(runs, 0, 1, 2));
    r.clear();
    r.push_back(row(1, "a")); r.push_back(row(1, "a")); r.push_back(row(1, "a", true));
    runs = Albums::find(r);
    assert(runs.size() == 1 && is(runs, 0, 0, 2));
    r.clear();
    r.push_back(row(1, "a")); r.push_back(row(1, "a", false, true)); r.push_back(row(1, "a"));
    assert(Albums::find(r).empty());
    r.clear();
    r.push_back(row(1, "a", true, true)); r.push_back(row(1, "a", true, true));
    assert(Albums::find(r).empty());
    // An id is any non-empty string, "0" and a space too, compared exactly.
    assert(is(Albums::find(Rows(2, row(1, "0"))), 0, 0, 2));
    assert(is(Albums::find(Rows(2, row(1, " "))), 0, 0, 2));
    r.clear();
    r.push_back(row(1, "a")); r.push_back(row(1, "A"));
    assert(Albums::find(r).empty());
    r.clear();
    r.push_back(row(1, "1")); r.push_back(row(1, "01"));
    assert(Albums::find(r).empty());
    // find leaves its rows alone and gives the same answer twice.
    r.assign(3, row(1, "a"));
    assert(Albums::find(r).size() == 1 && Albums::find(r).size() == 1 && r.size() == 3);
    puts("albums_edge_test: ok");
    return 0;
}
