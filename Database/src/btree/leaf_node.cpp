#include "../../include/btree/leaf_node.hpp"
#include <cstring>

constexpr uint64_t KEY_OFFSET = 0;
constexpr uint64_t KEY_SIZE = 4;
constexpr uint64_t LOCATION_OFFSET = KEY_OFFSET + KEY_SIZE;
constexpr uint64_t LOCATION_SIZE = 8;
constexpr uint64_t LENGTH_OFFSET = LOCATION_OFFSET + LOCATION_SIZE;
constexpr uint64_t LENGTH_SIZE = 4;
constexpr uint64_t ENTRY_SIZE = KEY_SIZE + LOCATION_SIZE + LENGTH_SIZE;

size_t leafFieldOffset(uint32_t index, size_t fieldOffset) {
    return HEADER_SIZE + (index * ENTRY_SIZE) + fieldOffset;
}

uint32_t readLeafKeyAt(Page* page, uint32_t index) {
    return readFieldAt<uint32_t>(page, leafFieldOffset(index, KEY_OFFSET));
}
void writeLeafKeyAt(Page* page, uint32_t index, uint32_t key) {
    writeFieldAt(page, leafFieldOffset(index, KEY_OFFSET), key);
}

uint64_t readLeafOffsetAt(Page* page, uint32_t index) {
    return readFieldAt<uint64_t>(page, leafFieldOffset(index, LOCATION_OFFSET));
}
void writeLeafOffsetAt(Page* page, uint32_t index, uint64_t offset) {
    writeFieldAt(page, leafFieldOffset(index, LOCATION_OFFSET), offset);
}

uint32_t readLeafLengthAt(Page* page, uint32_t index) {
    return readFieldAt<uint32_t>(page, leafFieldOffset(index, LENGTH_OFFSET));
}
void writeLeafLengthAt(Page* page, uint32_t index, uint32_t length) {
    writeFieldAt(page, leafFieldOffset(index, LENGTH_OFFSET), length);
}

bool leafFind(Page* page, uint32_t key, uint64_t& outOffset, uint32_t& outLength){
    uint32_t numKeys = getNumKeys(page);

    int32_t min = 0;
    int32_t max = static_cast<int32_t>(numKeys) - 1; 

    while(min <= max){
        int32_t mid = min + (max - min) / 2; 
        uint32_t middle_key = readLeafKeyAt(page, mid);

        if (key == middle_key){
            outOffset = readLeafOffsetAt(page, mid);
            outLength = readLeafLengthAt(page, mid);
            return true;
        } else if (key < middle_key){
            max = mid - 1;
        } else {
            min = mid + 1;
        }
    }
    return false;
}

uint64_t currentRecordsStart(Page* page) {
    uint32_t numKeys = getNumKeys(page);
    if (numKeys == 0) {
        return PAGE_SIZE;
    }
    return readLeafOffsetAt(page, numKeys - 1);
}

static uint32_t findInsertIndex(Page* page, uint32_t key) {
    uint32_t lo = 0, hi = getNumKeys(page);
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2;
        if (readLeafKeyAt(page, mid) < key) lo = mid + 1;
        else                                hi = mid;
    }
    return lo;
}

bool leafInsert(Page* page, uint32_t key, const std::vector<uint8_t>& record) {
    uint32_t n = getNumKeys(page);
    uint32_t idx = findInsertIndex(page, key);   // first index with key >= new key
    if (idx < n && readLeafKeyAt(page, idx) == key){
        throw std::runtime_error("duplicate key");
    }

    uint64_t newLen = record.size();
    uint64_t recordsStart = (n == 0) ? PAGE_SIZE : readLeafOffsetAt(page, n - 1);
    uint64_t arrayEnd = HEADER_SIZE + n * ENTRY_SIZE;
    if (recordsStart - arrayEnd < ENTRY_SIZE + newLen) return false;   // full, page untouched

    uint64_t base = (idx == 0) ? PAGE_SIZE : readLeafOffsetAt(page, idx - 1);

    // 3. slide records for keys >= new key down
    memmove(page->data + recordsStart - newLen,
            page->data + recordsStart,
            base - recordsStart);

    // 4. fix their offsets (before shifting the array, since this uses the old indexes)
    for (uint32_t i = idx; i < n; i++)
        writeLeafOffsetAt(page, i, readLeafOffsetAt(page, i) - newLen);

    // 5. place the new record
    uint64_t newOffset = base - newLen;
    memcpy(page->data + newOffset, record.data(), newLen);

    // 6. open a slot in the offset array and fill it
    memmove(page->data + leafFieldOffset(idx + 1, 0),
            page->data + leafFieldOffset(idx, 0),
            (n - idx) * ENTRY_SIZE);
    writeLeafKeyAt(page, idx, key);
    writeLeafOffsetAt(page, idx, newOffset);
    writeLeafLengthAt(page, idx, static_cast<uint32_t>(newLen));
    setNumKeys(page, n + 1);
    return true;
}

std::vector<uint8_t> readRecordAt(Page* page, uint64_t offset, uint32_t length){
    std::vector<uint8_t> record(length);
    memcpy(record.data(), page->data + offset, length);
    return record;
}

uint32_t splitLeafNode(Page* fullLeaf, Page* newLeaf){
    uint32_t numKeys = getNumKeys(fullLeaf);
    uint64_t recordsStart = readLeafOffsetAt(fullLeaf, numKeys - 1);
    uint64_t totalRecordBytes = PAGE_SIZE - recordsStart;
    uint64_t halfBytes = totalRecordBytes / 2; 
    
    uint64_t accumulated = 0;
    uint32_t splitIndex = 0;
    for(uint32_t i = 0; i < numKeys && accumulated < halfBytes; i++){
        accumulated += readLeafLengthAt(fullLeaf, i);
        if(accumulated >= halfBytes){
            splitIndex = i + 1;
        }
    }

    for(uint32_t i = splitIndex; i < numKeys; i++){
        uint32_t key = readLeafKeyAt(fullLeaf, i);
        uint64_t offset = readLeafOffsetAt(fullLeaf, i);
        uint32_t length = readLeafLengthAt(fullLeaf, i);

        std::vector<uint8_t> record = readRecordAt(fullLeaf, offset, length);

        leafInsert(newLeaf, key, record);
    }

    setNumKeys(fullLeaf, splitIndex);
    uint32_t splitKey = readLeafKeyAt(newLeaf, 0);

    fullLeaf->is_dirty = true;
    newLeaf->is_dirty = true;

    return splitKey;
}
bool leafDelete(Page* page, uint32_t key) {
    uint32_t n = getNumKeys(page);
    uint32_t idx = findInsertIndex(page, key);
    if (idx >= n || readLeafKeyAt(page, idx) != key) return false;   // not found, page untouched

    uint64_t o = readLeafOffsetAt(page, idx);          // where the doomed record starts
    uint32_t L = readLeafLengthAt(page, idx);          // how long it is
    uint64_t recordsStart = readLeafOffsetAt(page, n - 1);   // lowest offset (last index)

    // 1. The records for larger keys sit in [recordsStart, o). Slide them toward the
    //    end of the page by L, which closes the hole.
    memmove(page->data + recordsStart + L, page->data + recordsStart, o - recordsStart);

    // 2. Their offsets grow by L. Do this before step 3, because step 3 changes the indexes.
    for (uint32_t i = idx + 1; i < n; i++)
        writeLeafOffsetAt(page, i, readLeafOffsetAt(page, i) + L);

    // 3. Close the slot in the offset array.
    memmove(page->data + leafFieldOffset(idx, 0),
            page->data + leafFieldOffset(idx + 1, 0),
            (n - idx - 1) * ENTRY_SIZE);

    setNumKeys(page, n - 1);
    page->is_dirty = true;
    return true;
}
