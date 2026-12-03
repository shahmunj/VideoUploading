#pragma once
#include "../pager.hpp"
#include "../video.hpp"
#include "../video_serializer.hpp"
#include "node.hpp"
#include "leaf_node.hpp"
#include "internal_node.hpp"
#include "meta_page.hpp"
#include <cstdint>

class BTree {
public:
    BTree(Pager& pager);
    void insert(const Video& video);
    Video find(uint32_t id);

private:
    Pager& pager;
    uint64_t rootPage;

    Page* findLeafFor(uint32_t key, std::vector<uint64_t>& path, uint64_t& outLeafPageNum);
    void insertIntoParent(std::vector<uint64_t>& path, uint32_t splitKey, uint64_t newPageNum);
};