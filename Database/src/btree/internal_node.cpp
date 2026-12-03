#include "../../include/btree/internal_node.hpp"
#include <cstring>

constexpr uint64_t ENTRY_SIZE = 12; 
constexpr uint64_t POINTER_SIZE = 8;
constexpr uint64_t POINTER_OFFSET = 0;

uint64_t pointerOffset(uint32_t index){
    return HEADER_SIZE + (index * ENTRY_SIZE);
}

uint64_t keyOffset(uint32_t index){
    return pointerOffset(index) + POINTER_SIZE;
}

uint32_t readKeyAt(Page *page, uint32_t index){
    uint32_t key;
    memcpy(&key, page->data + keyOffset(index), sizeof(key));
    return key;
}

void writeKeyAt(Page* page, uint32_t index, uint32_t key){
    memcpy(page->data + keyOffset(index), &key, sizeof(key));
    page->is_dirty = true;
}

uint64_t readChildPointerAt(Page* page, uint32_t index){
    uint64_t pointer;
    memcpy(&pointer, page->data + pointerOffset(index), sizeof(pointer));
    return pointer;
}

void writeChildPointerAt(Page* page, uint32_t index, uint64_t childPageNumber){
    memcpy(page->data + pointerOffset(index), &childPageNumber, sizeof(childPageNumber));
    page->is_dirty = true;
}

uint64_t findChildPage(Page* page, uint32_t targetKey){
    uint32_t numKeys = getNumKeys(page);

    int32_t min = 0;
    int32_t max = static_cast<int32_t>(numKeys) - 1;
    int32_t result = static_cast<int32_t>(numKeys);

    while (min <= max) {
        int32_t middle = min + (max - min) / 2;
        uint32_t middle_key = readKeyAt(page, middle);

        if (targetKey < middle_key) {
            result = middle;
            max = middle - 1;
        } else {
            min = middle + 1;
        }
    }

    return readChildPointerAt(page, result);
}

bool internalNodeInsert(Page* page, uint32_t key, uint64_t rightChild) {
    uint32_t n = getNumKeys(page);

    if(n >= MAX_INTERNAL_KEYS){
        return false;
    }

    uint32_t i = 0;
    while(i < n && readKeyAt(page, i) < key){
        i++;
    }

    memmove(page->data + keyOffset(i) + ENTRY_SIZE, page->data + keyOffset(i), ENTRY_SIZE * (n - i));

    writeKeyAt(page, i, key);
    writeChildPointerAt(page, i + 1, rightChild);
    setNumKeys(page, n + 1);
    page->is_dirty = true;
    return true;
}

uint32_t splitInternalNode(Page* left, Page* right) {
    uint32_t n = getNumKeys(left);
    uint32_t mid = n / 2;
    uint32_t promoted = readKeyAt(left, mid);
    uint32_t rightCount = n - mid - 1;

    setNodeType(right, NodeType::INTERNAL);
    for (uint32_t i = 0; i < rightCount; i++)
        writeKeyAt(right, i, readKeyAt(left, mid + 1 + i));
    for (uint32_t i = 0; i <= rightCount; i++)
        writeChildPointerAt(right, i, readChildPointerAt(left, mid + 1 + i));
    setNumKeys(right, rightCount);

    setNumKeys(left, mid);
    return promoted;
}