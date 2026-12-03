#include "../include/pager.hpp"
#include "../include/video.hpp"
#include "../include/btree/btree.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <numeric>
#include <random>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

int testsRun = 0;
int testsPassed = 0;

void check(bool condition, const std::string& label) {
    testsRun++;
    if (condition) {
        testsPassed++;
        std::cout << "[PASS] " << label << "\n";
    } else {
        std::cout << "[FAIL] " << label << "\n";
    }
}

Video makeMixedVideo(uint32_t id) {
    Video v;
    v.id = id;
    v.title = "video" + std::to_string(id);
    v.description = std::string(10 + (id * 37) % 790, 'x');
    return v;
}

bool structureOk(BTree& tree, uint64_t expectedCount) {
    std::string error;
    uint64_t count = 0;
    if (!tree.validate(error, &count)) {
        std::cout << "structure error: " << error << "\n";
        return false;
    }
    if (count != expectedCount) {
        std::cout << "record count " << count << ", expected " << expectedCount << "\n";
        return false;
    }
    return true;
}

bool findableWithContents(BTree& tree, const std::vector<uint32_t>& ids) {
    for (uint32_t id : ids) {
        try {
            Video want = makeMixedVideo(id), got = tree.find(id);
            if (got.id != id || got.title != want.title || got.description != want.description) {
                std::cout << "wrong contents for id " << id << "\n";
                return false;
            }
        } catch (const std::exception&) {
            std::cout << "id " << id << " should exist but was not found\n";
            return false;
        }
    }
    return true;
}

bool allGone(BTree& tree, const std::vector<uint32_t>& ids) {
    for (uint32_t id : ids) {
        try {
            tree.find(id);
            std::cout << "id " << id << " should be gone but was found\n";
            return false;
        } catch (const std::runtime_error&) {}
    }
    return true;
}

void checkState(BTree& tree, const std::string& when,
                const std::vector<uint32_t>& alive, const std::vector<uint32_t>& gone) {
    check(findableWithContents(tree, alive), when + ": survivors findable with correct contents");
    check(allGone(tree, gone), when + ": deleted ids not found");
    check(structureOk(tree, alive.size()), when + ": structure valid, record count matches");
}

int main() {
    const std::string file = "delete_test.dat";
    std::remove(file.c_str());
    std::mt19937 rng(2024);

    std::vector<uint32_t> all(200);
    std::iota(all.begin(), all.end(), 1);
    std::vector<uint32_t> order = all;
    std::shuffle(order.begin(), order.end(), rng);

    // choose a random half to delete
    std::vector<uint32_t> pick = all;
    std::shuffle(pick.begin(), pick.end(), rng);
    std::set<uint32_t> doomedSet(pick.begin(), pick.begin() + 100);
    std::vector<uint32_t> doomed(doomedSet.begin(), doomedSet.end());
    std::vector<uint32_t> survivors;
    for (uint32_t id : all) if (!doomedSet.count(id)) survivors.push_back(id);

    {
        Pager pager(file);
        BTree tree(pager);
        for (uint32_t id : order) tree.insert(makeMixedVideo(id));

        bool allRemoved = true;
        for (uint32_t id : doomed) allRemoved = tree.remove(id) && allRemoved;
        check(allRemoved, "delete half: every remove returned true");
        check(!tree.remove(doomed[0]), "delete: removing an already-deleted id returns false");
        check(!tree.remove(9999), "delete: removing an id that never existed returns false");
        checkState(tree, "after deleting half", survivors, doomed);
    }
    {
        Pager pager(file);
        BTree tree(pager);
        checkState(tree, "after restart", survivors, doomed);

        // put the deleted ids back (in a fresh random order)
        std::shuffle(doomed.begin(), doomed.end(), rng);
        for (uint32_t id : doomed) tree.insert(makeMixedVideo(id));
        checkState(tree, "after re-inserting the deleted half", all, {});

        // now delete everything
        std::shuffle(order.begin(), order.end(), rng);
        bool allRemoved = true;
        for (uint32_t id : order) allRemoved = tree.remove(id) && allRemoved;
        check(allRemoved, "delete all: every remove returned true");
        checkState(tree, "after deleting everything", {}, all);

        // an emptied tree must still accept inserts
        std::shuffle(order.begin(), order.end(), rng);
        for (uint32_t id : order) tree.insert(makeMixedVideo(id));
        checkState(tree, "after refilling the emptied tree", all, {});
    }
    {
        Pager pager(file);
        BTree tree(pager);
        checkState(tree, "after final restart", all, {});
    }
    std::remove(file.c_str());

    std::cout << "\n" << testsPassed << " / " << testsRun << " passed\n";
    return testsPassed == testsRun ? 0 : 1;
}
