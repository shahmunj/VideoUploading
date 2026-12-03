#pragma once
#include "../pager.hpp"
#include "../video.hpp"
#include "../video_serializer.hpp"
#include "node.hpp"
#include "leaf_node.hpp"
#include "internal_node.hpp"
#include "meta_page.hpp"
#include <cstdint>
#include <string>
#include <unordered_set>

class BTree {
public:
    BTree(Pager& pager);
    void insert(const Video& video);
    Video find(uint32_t id);
    bool remove(uint32_t id);   // true if the record existed and was deleted
    // Walks the whole tree and checks its structure. Returns true if valid,
    // otherwise 'error' names the first problem found. recordCount (optional)
    // receives the total number of records found in the leaves.
    bool validate(std::string& error, uint64_t* recordCount = nullptr);

private:
    Pager& pager;
    uint64_t rootPage;

    Page* findLeafFor(uint32_t key, std::vector<uint64_t>& path, uint64_t& outLeafPageNum);
    void insertIntoParent(std::vector<uint64_t>& path, uint32_t splitKey, uint64_t newPageNum);

        struct Bounds {
        bool hasLow = false;
        bool hasHigh = false;
        uint32_t low = 0;     // inclusive
        uint32_t high = 0;    // exclusive
    };
    struct ValidationState {
        int leafDepth = -1;
        uint64_t recordCount = 0;
        std::unordered_set<uint64_t> seen;
        std::string error;
    };
    bool validateNode(uint64_t pageNum, Bounds b, int depth, ValidationState& st);
};