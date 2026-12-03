#include "../include/pager.hpp"
#include "../include/btree/node.hpp"
#include "../include/btree/leaf_node.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <iterator>
#include <map>
#include <numeric>
#include <random>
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

using Model = std::map<uint32_t, std::vector<uint8_t>>;   // what the page SHOULD contain

Page makeLeaf() {
    Page p{};
    memset(p.data, 0, PAGE_SIZE);
    setNodeType(&p, NodeType::LEAF);
    setNumKeys(&p, 0);
    return p;
}

// bytes depend on both key and position, so a wrongly shifted record can't look right
std::vector<uint8_t> makeRecord(uint32_t key, size_t len) {
    std::vector<uint8_t> r(len);
    for (size_t i = 0; i < len; i++) r[i] = static_cast<uint8_t>(key * 31 + i);
    return r;
}

bool insertRecord(Page& p, Model& m, uint32_t key, size_t len) {
    auto rec = makeRecord(key, len);
    if (!leafInsert(&p, key, rec)) return false;
    m[key] = rec;
    return true;
}

// Does the page hold exactly the model, in key order, packed back to back from the page end?
bool consistent(Page& p, const Model& m) {
    if (getNumKeys(&p) != m.size()) return false;
    uint32_t i = 0;
    uint64_t expectedTop = PAGE_SIZE;
    for (const auto& [key, rec] : m) {
        if (readLeafKeyAt(&p, i) != key) return false;
        uint64_t off = readLeafOffsetAt(&p, i);
        uint32_t len = readLeafLengthAt(&p, i);
        if (off + len != expectedTop) return false;      // packed, no gaps, in key order
        expectedTop = off;
        if (readRecordAt(&p, off, len) != rec) return false;

        uint64_t fo; uint32_t fl;
        if (!leafFind(&p, key, fo, fl) || fo != off || fl != len) return false;
        i++;
    }
    if (!m.empty() && expectedTop < 5 + m.size() * 16) return false;   // overlaps the offset array
    return true;
}

void testDeleteMiddle() {
    Page p = makeLeaf(); Model m;
    insertRecord(p, m, 10, 50); insertRecord(p, m, 20, 80); insertRecord(p, m, 30, 120);

    check(leafDelete(&p, 20), "middle: returns true");
    m.erase(20);
    check(consistent(p, m), "middle: remaining records intact and packed");
    uint64_t o; uint32_t l;
    check(!leafFind(&p, 20, o, l), "middle: deleted key is gone");
}

void testDeleteFirst() {
    Page p = makeLeaf(); Model m;
    insertRecord(p, m, 10, 50); insertRecord(p, m, 20, 80); insertRecord(p, m, 30, 120);

    check(leafDelete(&p, 10), "first: returns true");
    m.erase(10);
    check(consistent(p, m), "first: every other record moved and fixed correctly");
}

void testDeleteLast() {
    Page p = makeLeaf(); Model m;
    insertRecord(p, m, 10, 50); insertRecord(p, m, 20, 80); insertRecord(p, m, 30, 120);

    check(leafDelete(&p, 30), "last: returns true");
    m.erase(30);
    check(consistent(p, m), "last: nothing needs to move, rest intact");
}

void testDeleteOnlyRecord() {
    Page p = makeLeaf(); Model m;
    insertRecord(p, m, 42, 90);

    check(leafDelete(&p, 42), "only record: returns true");
    m.clear();
    check(getNumKeys(&p) == 0, "only record: page is empty");
    check(insertRecord(p, m, 7, 200), "only record: page accepts a record again");
    check(consistent(p, m), "only record: re-inserted record starts at the end of the page");
}

void testDeleteMissingKey() {
    Page p = makeLeaf(); Model m;
    insertRecord(p, m, 10, 50); insertRecord(p, m, 30, 80); insertRecord(p, m, 50, 120);
    Page before = p;

    check(!leafDelete(&p, 20), "missing key: returns false");
    check(memcmp(before.data, p.data, PAGE_SIZE) == 0, "missing key: page bytes untouched");
}

void testDeleteFromEmptyPage() {
    Page p = makeLeaf();
    check(!leafDelete(&p, 5), "empty page: returns false");
}

void testFreedSpaceIsReused() {
    Page p = makeLeaf(); Model m;
    uint32_t key = 1;
    while (insertRecord(p, m, key, 100)) key++;      // fill until the page rejects one
    check(m.size() >= 3, "freed space: page filled with several records");

    auto it = m.begin();
    std::advance(it, m.size() / 2);
    uint32_t victim = it->first;
    check(leafDelete(&p, victim), "freed space: delete succeeds on a full page");
    m.erase(victim);

    check(insertRecord(p, m, 1000, 100), "freed space: a same-sized record fits again");
    check(consistent(p, m), "freed space: page consistent after delete + insert");
}

void testDeleteEverythingShuffled() {
    Page p = makeLeaf(); Model m;
    std::vector<uint32_t> keys(30);
    std::iota(keys.begin(), keys.end(), 1);
    for (uint32_t k : keys) insertRecord(p, m, k, 20 + (k * 13) % 80);

    std::mt19937 rng(99);
    std::shuffle(keys.begin(), keys.end(), rng);
    bool ok = true;
    for (uint32_t k : keys) {
        if (!leafDelete(&p, k)) { ok = false; break; }
        m.erase(k);
        if (!consistent(p, m)) { std::cout << "inconsistent after deleting key " << k << "\n"; ok = false; break; }
    }
    check(ok, "shuffled delete: page consistent after every single delete");
    check(getNumKeys(&p) == 0, "shuffled delete: page ends up empty");
}

void testFuzz() {
    Page p = makeLeaf(); Model m;
    std::mt19937 rng(123);
    int inserts = 0, deletes = 0, fullRejections = 0;
    bool ok = true;

    for (int step = 0; step < 3000; step++) {
        uint32_t key = 1 + rng() % 120;
        if (m.count(key)) {
            ok = leafDelete(&p, key);
            m.erase(key);
            deletes++;
        } else if (insertRecord(p, m, key, 10 + rng() % 190)) {
            inserts++;
        } else {
            fullRejections++;
        }
        if (!ok || !consistent(p, m)) {
            std::cout << "fuzz failed at step " << step << "\n";
            ok = false;
            break;
        }
    }
    check(ok, "fuzz: 3000 random inserts and deletes, consistent after every step");
    check(deletes > 100 && inserts > 100 && fullRejections > 0,
          "fuzz: it really did both inserts and deletes, and hit a full page");
}

int main() {
    testDeleteMiddle();
    testDeleteFirst();
    testDeleteLast();
    testDeleteOnlyRecord();
    testDeleteMissingKey();
    testDeleteFromEmptyPage();
    testFreedSpaceIsReused();
    testDeleteEverythingShuffled();
    testFuzz();

    std::cout << "\n" << testsPassed << " / " << testsRun << " passed\n";
    return testsPassed == testsRun ? 0 : 1;
}
