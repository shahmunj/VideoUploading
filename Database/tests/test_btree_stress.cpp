#include "../include/pager.hpp"
#include "../include/video.hpp"
#include "../include/btree/btree.hpp"
#include <algorithm>
#include <cstdint>
#include <cstdio>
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

Video makeBigVideo(uint32_t id) {
    Video v;
    v.id = id;
    v.title = "video" + std::to_string(id);
    v.description = std::string(1000, 'x');
    return v;
}

bool allFindable(BTree& tree, const std::vector<uint32_t>& ids) {
    for (uint32_t id : ids) {
        try {
            if (tree.find(id).id != id) {
                std::cout << "wrong video for id " << id << "\n";
                return false;
            }
        } catch (const std::exception&) {
            std::cout << "id " << id << " not found\n";
            return false;
        }
    }
    return true;
}

void runCase(const std::string& name, const std::vector<uint32_t>& ids) {
    const std::string file = "stress_test.dat";
    std::remove(file.c_str());
    {
        Pager pager(file);
        BTree tree(pager);
        for (uint32_t id : ids) tree.insert(makeBigVideo(id));
        check(allFindable(tree, ids), name + ": all findable after inserts");
    }
    {
        Pager pager(file);
        BTree tree(pager);
        check(allFindable(tree, ids), name + ": all findable after restart");
    }
    std::remove(file.c_str());
}

int main() {
    std::vector<uint32_t> ids(30);
    std::iota(ids.begin(), ids.end(), 1);
    runCase("ascending 30", ids);

    std::mt19937 rng(42);   // fixed seed, so a failure reproduces
    std::shuffle(ids.begin(), ids.end(), rng);
    runCase("shuffled 30", ids);

    std::vector<uint32_t> big(200);
    std::iota(big.begin(), big.end(), 1);
    std::shuffle(big.begin(), big.end(), rng);
    runCase("shuffled 200", big);

    std::cout << "\n" << testsPassed << " / " << testsRun << " passed\n";
    return testsPassed == testsRun ? 0 : 1;
}