#pragma once
#include <cstdint>
#include <cstddef>

constexpr size_t PAGE_SIZE = 4096;

enum class PageType : uint8_t {
    HEADER    = 0x2A,
    LEAF      = 0x01,
    INTERNAL  = 0x02,
    FREE_LIST = 0x03
};

#pragma pack(push, 1)

struct DBHeader {
    PageType type;
    uint64_t root_page_id;
    uint64_t free_list_head;
};

struct NodeHeader {
    PageType type;
    uint64_t page_id;
    uint16_t key_count;
};

struct FreeListHeader {
    PageType type;
    uint64_t page_id;
    uint64_t next_page_id;
    uint16_t count;
};

#pragma pack(pop)

constexpr size_t MAX_FREE_IDS = (PAGE_SIZE - sizeof(FreeListHeader)) / sizeof(uint64_t);