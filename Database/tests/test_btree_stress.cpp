#include "../include/pager.hpp"
#include "../include/video.hpp"
#include "../include/btree/btree.hpp"
#include "../include/btree/node.hpp"
#include "../include/btree/internal_node.hpp"
#include "../include/btree/meta_page.hpp"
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
            Video v = tree.find(id);
            if (v.id != id || v.title != "video" + std::to_string(id) ||
                v.description != std::string(1000, 'x')) {
                std::cout << "wrong contents for id " << id << "\n";
                return false;
            }
        } catch (const std::exception&) {
            std::cout << "id " << id << " not found\n";
            return false;
        }
    }
    return true;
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

void runCase(const std::string& name, const std::vector<uint32_t>& ids) {
    const std::string file = "stress_test.dat";
    std::remove(file.c_str());
    {
        Pager pager(file);
        BTree tree(pager);
        for (uint32_t id : ids) tree.insert(makeBigVideo(id));
        check(allFindable(tree, ids), name + ": all findable after inserts");
        check(structureOk(tree, ids.size()), name + ": structure valid after inserts");
    }
    {
        Pager pager(file);
        BTree tree(pager);
        check(allFindable(tree, ids), name + ": all findable after restart");
        check(structureOk(tree, ids.size()), name + ": structure valid after restart");
    }
    std::remove(file.c_str());
}

void testValidatorCatchesCorruption() {
    const std::string file = "corrupt_test.dat";
    std::remove(file.c_str());
    {
        Pager pager(file);
        BTree tree(pager);
        for (uint32_t id = 1; id <= 30; id++) tree.insert(makeBigVideo(id));

        std::string error;
        check(tree.validate(error), "corruption test: healthy tree validates");

        Page* root = pager.getPage(getTreeRootPage(pager.getPage(0)));
        Page* firstChild = pager.getPage(readChildPointerAt(root, 0));
        check(getNodeType(firstChild) == NodeType::INTERNAL,
              "tree is 3+ levels deep (proves internal splits ran, so the small node limit applied)");

        writeKeyAt(root, 0, 999999);   // break the root's first separator
        check(!tree.validate(error), "corruption test: broken separator is detected");
        std::cout << "  (reported: " << error << ")\n";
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
    
    testValidatorCatchesCorruption();
    std::cout << "\n" << testsPassed << " / " << testsRun << " passed\n";
    return testsPassed == testsRun ? 0 : 1;
}