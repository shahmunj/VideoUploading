#include "../../include/btree/btree.hpp"

constexpr size_t MAX_RECORD_BYTES = 1500;   // well under a 4096-byte page

BTree::BTree(Pager& pager) : pager(pager) {
    if (pager.getNumPages() == 0) {
        uint64_t metaPageNum = pager.allocateNewPage();
        Page* metaPage = pager.getPage(metaPageNum);
        setNodeType(metaPage, NodeType::META);

        uint64_t rootPageNum = pager.allocateNewPage();
        Page* rootPage = pager.getPage(rootPageNum);
        setNodeType(rootPage, NodeType::LEAF);
        setNumKeys(rootPage, 0);

        setTreeRootPage(metaPage, rootPageNum);
        setFormatVersion(metaPage, 1);

        this->rootPage = rootPageNum;
    } else {
        Page* metaPage = pager.getPage(0);
        this->rootPage = getTreeRootPage(metaPage);
    }
}

void BTree::insert(const Video& video) {
    std::vector<uint8_t> record = serialize_video(video);
    if (record.size() > MAX_RECORD_BYTES) {
        throw std::runtime_error("record too large");
    }
    uint32_t video_id = video.id;

    std::vector<uint64_t> path;
    uint64_t targetPageNum;
    Page* targetPage = findLeafFor(video_id, path, targetPageNum);

    if (leafInsert(targetPage, video_id, record)) return;

    // The leaf is full: split it, link the new leaf into the tree, then retry the insert.
    uint64_t newPageNum = pager.allocateNewPage();
    Page* newPage = pager.getPage(newPageNum);
    setNodeType(newPage, NodeType::LEAF);
    setNumKeys(newPage, 0);

    uint32_t splitKey = splitLeafNode(targetPage, newPage);
    const uint32_t leafSplitKey = splitKey;   // splitKey is reused while climbing, so keep a copy
    bool linked = false;

    while (!path.empty()) {
        uint64_t parentPageNum = path.back();
        Page* parentPage = pager.getPage(parentPageNum);
        path.pop_back();

        if (internalNodeInsert(parentPage, splitKey, newPageNum)) {
            linked = true;
            break;                                // was: return
        }

        uint64_t newInternalPageNum = pager.allocateNewPage();
        Page* newInternalPage = pager.getPage(newInternalPageNum);
        setNodeType(newInternalPage, NodeType::INTERNAL);
        setNumKeys(newInternalPage, 0);

        uint32_t internalSplitKey = splitInternalNode(parentPage, newInternalPage);

        if (splitKey < internalSplitKey) {
            internalNodeInsert(parentPage, splitKey, newPageNum);
        } else {
            internalNodeInsert(newInternalPage, splitKey, newPageNum);
        }

        splitKey = internalSplitKey;
        newPageNum = newInternalPageNum;
        targetPageNum = parentPageNum;
    }

    if (!linked) {
        // The path ran out, so the node that split was the root: make a new root.
        uint64_t newInternalNodeNum = pager.allocateNewPage();
        Page* newInternalNode = pager.getPage(newInternalNodeNum);
        setNodeType(newInternalNode, NodeType::INTERNAL);
        setNumKeys(newInternalNode, 1);
        writeChildPointerAt(newInternalNode, 0, targetPageNum);
        writeKeyAt(newInternalNode, 0, splitKey);
        writeChildPointerAt(newInternalNode, 1, newPageNum);

        this->rootPage = newInternalNodeNum;
        Page* metaPage = pager.getPage(0);
        setTreeRootPage(metaPage, newInternalNodeNum);
    }

    // The tree is fully linked now, so a failure here can't orphan the new leaf.
    bool ok = (video_id < leafSplitKey) ? leafInsert(targetPage, video_id, record)
                                        : leafInsert(newPage, video_id, record);
    if (!ok) throw std::runtime_error("record does not fit after split");
}

Video BTree::find(uint32_t video_id) {
    std::vector<uint64_t> path;
    uint64_t targetLeafNum; 
    Page* targetLeaf = findLeafFor(video_id, path, targetLeafNum);

    uint64_t offset = 0;
    uint32_t length = 0;

    if (!leafFind(targetLeaf, video_id, offset, length)) {
        throw std::runtime_error("Video not found");
    }

    std::vector<uint8_t> videoData = readRecordAt(targetLeaf, offset, length);
    return deserialize_video(videoData);
}

Page* BTree::findLeafFor(uint32_t key, std::vector<uint64_t>& path, uint64_t& outLeafPageNum){
    uint64_t pageNum = this->rootPage;
    Page* page = pager.getPage(pageNum);

    while(getNodeType(page) == NodeType::INTERNAL){
        path.push_back(pageNum);
        pageNum = findChildPage(page, key);
        page = pager.getPage(pageNum);
    }

    outLeafPageNum = pageNum;
    return page;
}


constexpr uint64_t LEAF_ENTRY_BYTES = 16;   // key (4) + offset (8) + length (4)

bool BTree::validate(std::string& error, uint64_t* recordCount) {
    if (getTreeRootPage(pager.getPage(0)) != rootPage) {
        error = "meta page root does not match BTree::rootPage";
        return false;
    }
    ValidationState st;
    if (!validateNode(rootPage, Bounds{}, 0, st)) {
        error = st.error;
        return false;
    }
    if (recordCount) *recordCount = st.recordCount;
    return true;
}

bool BTree::validateNode(uint64_t pageNum, Bounds b, int depth, ValidationState& st) {
    auto fail = [&](const std::string& msg) {
        st.error = "page " + std::to_string(pageNum) + " (depth " + std::to_string(depth) + "): " + msg;
        return false;
    };

    if (pageNum == 0 || pageNum >= pager.getNumPages()) return fail("page number out of range");
    if (!st.seen.insert(pageNum).second) return fail("page reached more than once (shared child or cycle)");

    Page* page = pager.getPage(pageNum);
    NodeType type = getNodeType(page);
    uint32_t n = getNumKeys(page);

    // ---------- leaf ----------
    if (type == NodeType::LEAF) {
        if (st.leafDepth == -1) st.leafDepth = depth;
        else if (st.leafDepth != depth)
            return fail("leaf depth " + std::to_string(depth) + " differs from other leaves (" +
                        std::to_string(st.leafDepth) + ")");

        if (n > (PAGE_SIZE - HEADER_SIZE) / LEAF_ENTRY_BYTES) return fail("num_keys too large for a leaf");

        uint64_t expectedTop = PAGE_SIZE;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t key = readLeafKeyAt(page, i);
            if (i > 0 && key <= readLeafKeyAt(page, i - 1))
                return fail("leaf keys not strictly ascending at index " + std::to_string(i));
            if (b.hasLow && key < b.low)
                return fail("key " + std::to_string(key) + " is below its parent's lower bound");
            if (b.hasHigh && key >= b.high)
                return fail("key " + std::to_string(key) + " is at or above its parent's upper bound");

            uint64_t off = readLeafOffsetAt(page, i);
            uint32_t len = readLeafLengthAt(page, i);
            if (off + len != expectedTop)
                return fail("records not packed in key order at index " + std::to_string(i));
            expectedTop = off;

            try {
                Video v = deserialize_video(readRecordAt(page, off, len));
                if (v.id != key)
                    return fail("record at index " + std::to_string(i) + " holds id " +
                                std::to_string(v.id) + " but its key is " + std::to_string(key));
            } catch (const std::exception&) {
                return fail("record at index " + std::to_string(i) + " could not be deserialized");
            }
        }
        if (n > 0 && expectedTop < HEADER_SIZE + n * LEAF_ENTRY_BYTES)
            return fail("record area overlaps the offset array");

        st.recordCount += n;
        return true;
    }

    // ---------- internal ----------
    if (type != NodeType::INTERNAL) return fail("unexpected node type");
    if (n < 1) return fail("internal node has no keys");
    if (n > MAX_INTERNAL_KEYS) return fail("internal node over capacity");

    for (uint32_t i = 0; i < n; i++) {
        uint32_t key = readKeyAt(page, i);
        if (i > 0 && key <= readKeyAt(page, i - 1))
            return fail("internal keys not strictly ascending at index " + std::to_string(i));
        if (b.hasLow && key < b.low) return fail("separator below its parent's lower bound");
        if (b.hasHigh && key >= b.high) return fail("separator at or above its parent's upper bound");
    }

    // child i covers [key[i-1], key[i]); the outer children inherit this node's bounds
    for (uint32_t i = 0; i <= n; i++) {
        Bounds cb;
        cb.hasLow  = (i > 0) ? true : b.hasLow;
        cb.low     = (i > 0) ? readKeyAt(page, i - 1) : b.low;
        cb.hasHigh = (i < n) ? true : b.hasHigh;
        cb.high    = (i < n) ? readKeyAt(page, i) : b.high;
        if (!validateNode(readChildPointerAt(page, i), cb, depth + 1, st)) return false;
    }
    return true;
}
bool BTree::remove(uint32_t video_id) {
    std::vector<uint64_t> path;
    uint64_t leafNum;
    Page* leaf = findLeafFor(video_id, path, leafNum);
    return leafDelete(leaf, video_id);
}
