# VideoUploading

[![tests](https://github.com/shahmunj/VideoUploading/actions/workflows/tests.yml/badge.svg)](https://github.com/shahmunj/VideoUploading/actions/workflows/tests.yml)

A video hosting platform built from scratch, starting with a **hand-built, persistent database engine in C++17**: paged file storage, a B-tree index, binary serialization, and a structural validator. No SQLite, no ORM.

The goal is to understand what sits under the tools most developers take for granted: how a database lays data out on disk, finds a record in O(log n) page reads, and survives a restart.

## Quick example

```cpp
Pager pager("videos.dat");   // opens or creates the file
BTree tree(pager);           // creates the meta page and root leaf if the file is new

tree.insert(video);                  // throws if the id already exists or the record is too large
Video v = tree.find(47);             // throws std::runtime_error if the id is missing
bool removed = tree.remove(47);      // false if the id was not present
```

Data is flushed to disk when the `Pager` is destroyed, so it persists across runs.

## Architecture

```
Video struct
   │  serialize_video / deserialize_video      (video_serializer)
   ▼
BTree            insert / find / remove / validate
   │  uses node-level helpers
   ▼
leaf_node · internal_node · meta_page · node     (page layout)
   │  fixed 4096-byte Page buffers
   ▼
Pager            page cache, dirty flags, flush on destruction
   ▼
videos.dat
```

Each layer only talks to the one below it, which is what makes each one testable in isolation.

## On-disk format

All pages are 4096 bytes. Integers are fixed-width (`uint32_t` keys and ids, `uint64_t` page numbers and offsets) in native byte order.

**Shared header (5 bytes):** `node_type` (uint8: LEAF, INTERNAL, META) then `num_keys` (uint32).

**Meta page (page 0):** header, then `root_page` (uint64 at offset 5) and `format_version` (uint32 at offset 13). The root can move when the tree grows, so it lives here instead of being assumed.

**Internal node:** children and separator keys interleaved.

```
header | ptr0 key0 | ptr1 key1 | ... | ptrN
          (12-byte entries)        (trailing 8-byte pointer)
```

A key equal to a separator routes to the right child. The maximum is 340 keys per node.

**Leaf node (slotted page):**

```
header | slot0 slot1 slot2 ... →            ← ... rec2 rec1 rec0
         (16 bytes: key 4, offset 8, length 4)   records packed from the page end
```

Slots are sorted by key, and records are packed back to back in key order, so the slot with the highest index holds the lowest offset.

## Design decisions

- **B-tree index.** Lookups cost one page read per level instead of a full scan.
- **4 KB pages.** They match the common OS page size and are the unit of every read and write.
- **Fixed-width types.** The file format does not depend on the platform's `int` or `long` sizes.
- **Leaf split copies the key up, internal split moves it up.** The new right leaf's first key is copied into the parent because it still lives in the leaf. An internal split moves the middle key up, so it ends up in neither half.
- **Packed, ordered records.** Inserts and deletes shift record bytes with `memmove`, which keeps free space contiguous and avoids fragmentation, at the cost of more bytes moved per write.
- **Bottom-up insert with a path stack.** `findLeafFor` records the ancestor pages it passes, so a split can walk back up without parent pointers. That leaves no parent pointers to keep in sync.
- **Record size cap (1500 bytes).** This guarantees a record fits after a leaf split, so the retry insert cannot fail. Oversized records are rejected before the tree is touched.
- **Meta page and in-memory root.** `BTree::rootPage` caches the meta value, and both are updated together when a new root is created.

## Build and test

```bash
cmake -B build
cmake --build build
./build/btree_stress_test      # run any test executable
```

| Executable | Covers |
|---|---|
| `serializer_tests` | Video round-trips, edge cases, byte counts |
| `pager_tests` | Allocation, caching, dirty flush, persistence |
| `node_tests` | Header, leaf, internal and meta page primitives |
| `internal_node_tests` | `internalNodeInsert` and `splitInternalNode` |
| `leaf_delete_tests` | `leafDelete`, fuzzed against a `std::map` model |
| `integration_test` | Node code on real Pager pages, plus restart |
| `btree_integration_test` | Insert, find and restart through `BTree` |
| `btree_stress_test` | Ascending, shuffled and mixed-size inserts, plus restart |
| `btree_delete_test` | Delete half, delete all, refill, restart |

CI runs the suite on every push (GitHub Actions, Ubuntu / GCC).

### Verifying structure

`BTree::validate(error, &count)` walks the whole tree and checks that:

- keys are strictly ascending within every node
- every key lies inside its parent's separator bounds
- all leaves sit at the same depth
- no page is reached twice
- records are packed in key order and each record's id matches its key
- the meta page's root matches the in-memory root

A test deliberately corrupts a separator to prove the validator can fail.

### Small internal nodes

Reaching a 3-level tree with 340-key nodes would take a huge number of inserts. The stress and delete tests compile with `SMALL_INTERNAL_NODES`, which caps internal nodes at 3 keys so deep trees and internal splits are exercised with only a few hundred records.

## Known limitations

- **Not a full B+ tree.** Leaves have no `next_leaf` link, so there is no range scan yet.
- **Deletes do not merge or reclaim pages.** Empty leaves stay in the tree and free space is not reused across pages.
- **No crash safety.** Pages are written when the `Pager` is destroyed, with no write-ahead log, so a crash mid-session can lose or corrupt data.
- **No `update`.** Replacing a record means remove then insert.
- **Single-threaded**, with unique `uint32_t` keys.

## Roadmap

- `update`, then `next_leaf` linking and range scans
- Page merging and a free list
- Write-ahead logging
- Moving large descriptions out of the leaf into a blob store
- A hand-built HTTP server and JSON API on top, with Range-request streaming

## Project layout

```
VideoUploading/
├── Database/
│   ├── include/        # headers (pager, btree, node layouts, video model)
│   ├── src/            # pager, serializer, btree/{btree,node,leaf_node,internal_node,meta_page}
│   └── tests/          # one test executable per layer
├── .github/workflows/tests.yml
├── CMakeLists.txt
└── README.md
```

## License

See [LICENSE](./LICENSE).
