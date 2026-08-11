# Persistent Copy-on-Write B+ Tree Storage Engine

A crash-safe key-value storage engine in C++17, built on a copy-on-write B+ tree over a memory-mapped file. Readers are lock-free and always see a consistent snapshot; writers commit atomically by swapping the root pointer. Freed pages are reclaimed safely with a quiescent-state-based scheme.

Built with the C++ standard library only (no external dependencies). Developed as a course project during my M.S. in Data Science at the Ukrainian Catholic University (2026).

## Features

- **Crash-safe commits:** path copying plus a single atomic root-pointer update, so a crash never leaves a half-written tree.
- **Snapshot reads:** lock-free concurrent readers observe a point-in-time version of the tree.
- **Space reclamation:** orphaned pages are recycled through an on-disk free list once no reader can see them (QSBR).
- **Pluggable storage:** `mmap`-backed pager for persistence and an in-memory pager for testing.
- **Tests:** unit, integration (durability and recovery) and concurrency/space-reuse stress tests via CTest.

## Design Notes

### 1. On-Disk Page Format
The storage engine divides the memory-mapped file into fixed-size pages of 4096 bytes. The architecture employs four distinct page types, identified by a 1-byte marker at the beginning of each page:
* **Header Page (0x2A):** Always located at page ID 0. It stores the atomic `root_page_id` and the `free_list_head` pointer.
* **Leaf Node (0x01):** Stores actual key-value pairs. Keys and values are arbitrary byte arrays. Entries are sorted lexicographically to enable binary search.
* **Internal Node (0x02):** Stores routing keys and child page pointers.
* **Free-List Page (0x03):** Acts as a container (array) for reclaimed page IDs. It contains a header with a `next_page_id` pointer and a `count` of available IDs, followed by an array of recyclable `uint64_t` page IDs.

### 2. Copy-on-Write (CoW) Commit
To ensure atomicity and durability without modifying data in place, the engine uses a Copy-on-Write (path copying) strategy. 
* During a `put()` operation, the engine traverses the tree and creates new copies of every node along the path from the root to the target leaf. 
* Once the new nodes are fully constructed and written to memory, the `msync` syscall flushes the changes to disk.
* The transaction is committed via a single atomic write to the `root_page_id` in the Header Page. This ensures that readers always see a consistent, point-in-time snapshot of the tree.

### 3. Space Reclamation Scheme (Deferred Reclamation)
Naively reclaiming orphaned pages immediately after a CoW update would corrupt the data for concurrent lock-free readers. To safely reuse space, the engine implements a Quiescent State Based Reclamation (QSBR) mechanism:
* **Active Readers Counter:** An atomic `active_readers` counter tracks the number of threads currently executing a `get()` operation.
* **Pending Garbage:** During a write transaction, orphaned page IDs are pushed into a local `pending_free_pages` vector.
* **Safe Reuse:** The writer checks the `active_readers` counter. If it is exactly `0` (a quiescent state), it is guaranteed that no readers are observing old tree snapshots. The writer then safely moves the pending pages into the Free-List containers on disk.
* **Allocation:** Future `put()` operations first pop IDs from the Free-List containers before expanding the file via `ftruncate`.

---

## Project Structure
The project is modularized to strictly separate the tree algorithm, node serialization, and page management:
* `btree.h`: Core B-Tree logic, recursive Copy-on-Write algorithms, and concurrency control.
* `ipager.h` / `mmap_pager.h` / `in_memory_pager.h`: Abstraction and implementations for page management (memory-mapped file and RAM-only for testing).
* `node.h` / `node_builder.h`: Low-level byte serialization, deserialization, and layout management for tree nodes.
* `main.cpp`: The entry point for the main database application.
* `tests/unit_test.cpp`: Unit tests for core tree correctness against an in-memory backend.
* `tests/integration_test.cpp`: Integration tests verifying durability and recovery using the real mmap backend.
* `tests/concurrency_test.cpp`: Stress tests validating lock-free concurrent reads and space reclamation/reuse bounds.

---

## Build and Testing
This project strictly adheres to the constraint of using only the C++ Standard Library for the core engine. It utilizes CMake as the build system and requires a C++17 compatible compiler with threading support.

**Compilation:**
You can build the project by running the following standard CMake commands from the root directory:

```bash
mkdir build
cd build
cmake ..
cmake --build .
```

**Execution and Testing:**
The CMake configuration compiles the main application along with three separate test suites. You can run all tests automatically using CTest:

```bash
ctest --output-on-failure
```

Alternatively, you can execute the compiled test binaries manually from within the `build` directory to see detailed output for specific scenarios:

* **Unit Tests (`./unit_test`)**
* **Integration Tests (`./integration_test`)**
* **Concurrency & Space Reuse Tests (`./concurrency_test`)**
* **Main Application (`./db_app`)**
