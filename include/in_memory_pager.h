#pragma once
#include "format.h"
#include "ipager.h"
#include <vector>
#include <stdexcept>
#include <cstring>

class InMemoryPager : public IPager {
private:
    std::vector<uint8_t> memory;

    void extend_memory(size_t new_size) {
        if (new_size > memory.size()) {
            // Розширюємо вектор і заповнюємо нове місце нулями
            memory.resize(new_size, 0);
        }
    }

public:
    InMemoryPager() {
        // Ініціалізуємо першу сторінку (Header) при створенні бази
        extend_memory(PAGE_SIZE);
        DBHeader* header = reinterpret_cast<DBHeader*>(memory.data());
        header->type = PageType::HEADER;
        header->root_page_id = 0;
        header->free_list_head = 0;
    }

    ~InMemoryPager() override = default;

    uint8_t* get_page(uint64_t page_id) override {
        size_t offset = page_id * PAGE_SIZE;
        if (offset >= memory.size()) {
            extend_memory(offset + PAGE_SIZE);
        }
        return memory.data() + offset;
    }

    uint64_t allocate_page() override {
        // Повністю дублюємо логіку роботи з контейнерами Free-list, 
        // щоб тести перевіряли реальний формат сторінок.
        DBHeader* db_header = reinterpret_cast<DBHeader*>(memory.data());
        uint64_t head_id = db_header->free_list_head;

        if (head_id != 0) {
            FreeListHeader* free_header = reinterpret_cast<FreeListHeader*>(memory.data() + head_id * PAGE_SIZE);

            if (free_header->count > 0) {
                free_header->count--;
                uint64_t* ids = reinterpret_cast<uint64_t*>(reinterpret_cast<uint8_t*>(free_header) + sizeof(FreeListHeader));
                return ids[free_header->count];
            } else {
                uint64_t next_head = free_header->next_page_id;
                db_header->free_list_head = next_head;
                return head_id;
            }
        }

        uint64_t new_page_id = memory.size() / PAGE_SIZE;
        extend_memory(memory.size() + PAGE_SIZE);
        return new_page_id;
    }

    void free_page(uint64_t page_id) override {
        if (page_id == 0) return;

        DBHeader* db_header = reinterpret_cast<DBHeader*>(memory.data());
        uint64_t head_id = db_header->free_list_head;

        if (head_id != 0) {
            FreeListHeader* free_header = reinterpret_cast<FreeListHeader*>(memory.data() + head_id * PAGE_SIZE);

            if (free_header->count < MAX_FREE_IDS) {
                uint64_t* ids = reinterpret_cast<uint64_t*>(reinterpret_cast<uint8_t*>(free_header) + sizeof(FreeListHeader));
                ids[free_header->count] = page_id;
                free_header->count++;
                return;
            }
        }

        FreeListHeader* new_head = reinterpret_cast<FreeListHeader*>(memory.data() + page_id * PAGE_SIZE);
        new_head->type = PageType::FREE_LIST;
        new_head->page_id = page_id;
        new_head->next_page_id = head_id;
        new_head->count = 0;

        db_header->free_list_head = page_id;
    }

    void sync() override {
        // У пам'яті нам не потрібно нічого скидати на диск
    }
};