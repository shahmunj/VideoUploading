#include "../../include/btree/btree.hpp"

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
    uint32_t video_id = video.id;

    std::vector<uint64_t> path;
    uint64_t targetPageNum;
    Page* targetPage = findLeafFor(video_id, path, targetPageNum);
    
    //if we are unable to insert the leaf (because the leaf is full)
    //then in the base case where the leaf is the root node
    //we create an internal node that is now the new root
    //and we slit the leaf
    //then put the two new leaves and the internal node root
    // points to the two new leaves

    if (!leafInsert(targetPage, video.id, record)) {
        uint64_t newPageNum = pager.allocateNewPage();
        Page* newPage = pager.getPage(newPageNum);
        setNodeType(newPage, NodeType::LEAF);
        setNumKeys(newPage, 0);
        
        //split the full leaf and get the key that we split
        uint32_t splitKey = splitLeafNode(targetPage, newPage);

        //reinserting again
        if (video.id < splitKey) {
            leafInsert(targetPage, video.id, record);
        } else {
            leafInsert(newPage, video.id, record);
        }

        while(!path.empty()) {
            uint64_t parentPageNum = path.back();
            Page* parentPage = pager.getPage(parentPageNum);
            path.pop_back();

            if(internalNodeInsert(parentPage, splitKey, newPageNum)){
                return;
            }
            
            uint64_t newInternalPageNum = pager.allocateNewPage();
            Page* newInternalPage = pager.getPage(newInternalPageNum);
            setNodeType(newInternalPage, NodeType::INTERNAL);
            setNumKeys(newInternalPage, 0);

            uint32_t internalSplitKey = splitInternalNode(parentPage, newInternalPage);
            
            if(splitKey < internalSplitKey){
                internalNodeInsert(parentPage, splitKey, newPageNum);
            } else {
                internalNodeInsert(newInternalPage, splitKey, newPageNum);
            }

            splitKey = internalSplitKey;
            newPageNum = newInternalPageNum;
            targetPageNum = parentPageNum;
        }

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