#include "../include/pager.hpp"
#include "../include/btree/node.hpp"
#include "../include/btree/internal_node.hpp"
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <iostream>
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

// keys.size() keys and keys.size() + 1 child pointers
Page makeNode(const std::vector<uint32_t>& keys, const std::vector<uint64_t>& ptrs) {
    Page p{};
    memset(p.data, 0, PAGE_SIZE);
    setNodeType(&p, NodeType::INTERNAL);
    setNumKeys(&p, static_cast<uint32_t>(keys.size()));
    for (uint32_t i = 0; i < keys.size(); i++) writeKeyAt(&p, i, keys[i]);
    for (uint32_t i = 0; i < ptrs.size(); i++) writeChildPointerAt(&p, i, ptrs[i]);
    return p;
}

bool nodeIs(Page& p, const std::vector<uint32_t>& keys, const std::vector<uint64_t>& ptrs) {
    if (getNumKeys(&p) != keys.size()) return false;
    for (uint32_t i = 0; i < keys.size(); i++)
        if (readKeyAt(&p, i) != keys[i]) return false;
    for (uint32_t i = 0; i <= keys.size(); i++)
        if (readChildPointerAt(&p, i) != ptrs[i]) return false;
    return true;
}

// a node with n keys: key i = (i + 1) * 10, pointer i = 1000 + i
void fillSequential(uint32_t n, std::vector<uint32_t>& keys, std::vector<uint64_t>& ptrs) {
    keys.clear();
    ptrs.clear();
    for (uint32_t i = 0; i < n; i++) keys.push_back((i + 1) * 10);
    for (uint32_t i = 0; i <= n; i++) ptrs.push_back(1000 + i);
}

void testMiddleInsert() {
    Page p = makeNode({10, 20}, {100, 200, 300});
    check(internalNodeInsert(&p, 15, 250), "middle: returns true");
    check(nodeIs(p, {10, 15, 20}, {100, 200, 250, 300}),
          "middle: key sorted, new child sits right after the child that split");
}

void testAppendInsert() {
    Page p = makeNode({10, 20}, {100, 200, 300});
    check(internalNodeInsert(&p, 30, 400), "append: returns true");
    check(nodeIs(p, {10, 20, 30}, {100, 200, 300, 400}), "append: new key and child at the end");
}

void testFrontInsert() {
    Page p = makeNode({10, 20}, {100, 200, 300});
    check(internalNodeInsert(&p, 5, 150), "front: returns true");
    check(nodeIs(p, {5, 10, 20}, {100, 150, 200, 300}), "front: everything shifted right, pointer 0 untouched");
}

void testInsertIntoEmptyNode() {
    Page p = makeNode({}, {100});   // pointer 0 set, no keys
    check(internalNodeInsert(&p, 10, 200), "empty node: returns true");
    check(nodeIs(p, {10}, {100, 200}), "empty node: pointer 0 untouched, new key and child added");
}

void testShuffledInserts() {
    std::vector<uint32_t> order(100);
    std::iota(order.begin(), order.end(), 1);
    std::mt19937 rng(7);
    std::shuffle(order.begin(), order.end(), rng);

    Page p = makeNode({}, {0});
    bool allOk = true;
    for (uint32_t k : order) allOk = internalNodeInsert(&p, k, k * 100) && allOk;
    check(allOk, "shuffled: all 100 inserts succeeded");

    // every key must still be followed by its own right child
    std::vector<uint32_t> keys(100);
    std::iota(keys.begin(), keys.end(), 1);
    std::vector<uint64_t> ptrs = {0};
    for (uint32_t k : keys) ptrs.push_back(k * 100);
    check(nodeIs(p, keys, ptrs), "shuffled: keys sorted and each key paired with its own child");
}

void testFullNodeRejectsInsert() {
    std::vector<uint32_t> keys;
    std::vector<uint64_t> ptrs;
    fillSequential(MAX_INTERNAL_KEYS, keys, ptrs);
    Page p = makeNode(keys, ptrs);
    Page before = p;

    check(!internalNodeInsert(&p, 15, 555), "full node: returns false");
    check(getNumKeys(&p) == MAX_INTERNAL_KEYS, "full node: num_keys unchanged");
    check(memcmp(before.data, p.data, PAGE_SIZE) == 0, "full node: page bytes completely untouched");
}

void testFrontInsertIntoAlmostFullNode() {
    // the largest possible shift: every entry moves, and the last pointer ends at the page's last used byte
    std::vector<uint32_t> keys;
    std::vector<uint64_t> ptrs;
    fillSequential(MAX_INTERNAL_KEYS - 1, keys, ptrs);
    Page p = makeNode(keys, ptrs);

    check(internalNodeInsert(&p, 1, 7777), "almost full: front insert returns true");

    std::vector<uint32_t> expectedKeys = {1};
    expectedKeys.insert(expectedKeys.end(), keys.begin(), keys.end());
    std::vector<uint64_t> expectedPtrs = {ptrs[0], 7777};
    expectedPtrs.insert(expectedPtrs.end(), ptrs.begin() + 1, ptrs.end());
    check(nodeIs(p, expectedKeys, expectedPtrs), "almost full: all entries shifted correctly, last pointer intact");
}

void testSplitFourKeys() {
    Page left = makeNode({10, 20, 30, 40}, {100, 200, 300, 400, 500});
    Page right{};
    memset(right.data, 0, PAGE_SIZE);

    uint32_t promoted = splitInternalNode(&left, &right);
    check(promoted == 30, "split (4 keys): middle key is promoted");
    check(nodeIs(left, {10, 20}, {100, 200, 300}), "split (4 keys): left keeps keys 10, 20 and pointers 100, 200, 300");
    check(nodeIs(right, {40}, {400, 500}), "split (4 keys): right gets key 40 and pointers 400, 500");
}

void testSplitFullNode() {
    std::vector<uint32_t> keys;
    std::vector<uint64_t> ptrs;
    fillSequential(MAX_INTERNAL_KEYS, keys, ptrs);
    Page left = makeNode(keys, ptrs);
    Page right{};
    memset(right.data, 0, PAGE_SIZE);

    uint32_t n = MAX_INTERNAL_KEYS;
    uint32_t mid = n / 2;
    uint32_t promoted = splitInternalNode(&left, &right);
    check(promoted == keys[mid], "split (full node): middle key is promoted");

    std::vector<uint32_t> lk(keys.begin(), keys.begin() + mid);
    std::vector<uint64_t> lp(ptrs.begin(), ptrs.begin() + mid + 1);
    std::vector<uint32_t> rk(keys.begin() + mid + 1, keys.end());
    std::vector<uint64_t> rp(ptrs.begin() + mid + 1, ptrs.end());
    check(nodeIs(left, lk, lp) && nodeIs(right, rk, rp),
          "split (full node): keys and pointers divided correctly, promoted key in neither half");

    // both halves must have room for the entry that triggered the split
    bool leftOk = internalNodeInsert(&left, 5, 123);
    bool rightOk = internalNodeInsert(&right, 1000000, 456);
    check(leftOk && rightOk, "split (full node): both halves can accept a new entry afterwards");
}

int main() {
    testMiddleInsert();
    testAppendInsert();
    testFrontInsert();
    testInsertIntoEmptyNode();
    testShuffledInserts();
    testFullNodeRejectsInsert();
    testFrontInsertIntoAlmostFullNode();
    testSplitFourKeys();
    testSplitFullNode();

    std::cout << "\n" << testsPassed << " / " << testsRun << " passed\n";
    return testsPassed == testsRun ? 0 : 1;
}
