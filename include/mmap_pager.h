#pragma once
#include "format.h"
#include "ipager.h"
#include <string>
#include <stdexcept>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#include <atomic>
#include <vector>
#include <mutex>

struct OldMapping {
    uint8_t* ptr;
    size_t size;
};

class MmapPager : public IPager {
private:
    int fd;
    std::atomic<size_t> file_size{0};
    std::atomic<size_t> mmap_size{0}; // точний розмір поточного мапінгу
    std::atomic<uint8_t*> mmap_ptr{nullptr};
    
    std::vector<OldMapping> old_mappings;
    std::mutex remap_mutex;

    void extend_file(size_t new_size) {
        if (ftruncate(fd, new_size) == -1) {
            throw std::runtime_error("Failed to extend file");
        }
        file_size.store(new_size, std::memory_order_release);
    }

    void remap() {
        std::lock_guard<std::mutex> lock(remap_mutex);
        size_t current_file_size = file_size.load(std::memory_order_acquire);
        uint8_t* old_ptr = mmap_ptr.load(std::memory_order_acquire);
        size_t old_size = mmap_size.load(std::memory_order_acquire); // Беремо точний СТАРИЙ розмір
        
        uint8_t* new_ptr = static_cast<uint8_t*>(mmap(nullptr, current_file_size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0));
        if (new_ptr == MAP_FAILED) {
            throw std::runtime_error("mmap failed");
        }
        
        mmap_ptr.store(new_ptr, std::memory_order_release);
        mmap_size.store(current_file_size, std::memory_order_release); // Оновлюємо поточний розмір
        
        if (old_ptr != nullptr && old_ptr != MAP_FAILED) {
            // зберігаємо правильний старий розмір, тому munmap не відріже зайвого
            old_mappings.push_back({old_ptr, old_size}); 
        }
    }

public:
    MmapPager(const std::string& filename) {
        fd = open(filename.c_str(), O_RDWR | O_CREAT, 0666);
        if (fd == -1) throw std::runtime_error("Failed to open file");

        struct stat st;
        fstat(fd, &st);
        size_t initial_size = st.st_size;
        file_size.store(initial_size, std::memory_order_release);
        mmap_size.store(initial_size, std::memory_order_release);

        if (initial_size == 0) {
            extend_file(PAGE_SIZE);
            remap();
            
            uint8_t* ptr = mmap_ptr.load(std::memory_order_acquire);
            DBHeader* header = reinterpret_cast<DBHeader*>(ptr);
            header->type = PageType::HEADER;
            header->root_page_id = 0;
            header->free_list_head = 0;
            
            sync();
        } else {
            remap();
        }
    }

    ~MmapPager() override {
        uint8_t* ptr = mmap_ptr.load(std::memory_order_acquire);
        size_t size = mmap_size.load(std::memory_order_acquire);
        if (ptr != MAP_FAILED && ptr != nullptr) {
            munmap(ptr, size);
        }
        // Безпечно звільняємо старі мапінги за їхнім реальним розміром
        for (auto& mapping : old_mappings) {
            munmap(mapping.ptr, mapping.size);
        }
        close(fd);
    }
    uint8_t* get_page(uint64_t page_id) override {
        size_t offset = page_id * PAGE_SIZE;
        size_t current_size = file_size.load(std::memory_order_acquire);
        
        // Перевіряємо межі та розширюємо файл (викликається лише письменником)
        if (offset >= current_size) {
            extend_file(offset + PAGE_SIZE);
            remap();
        }
        
        // Атомарно отримуємо поточний вказівник. Навіть якщо відбудеться remap(), 
        // цей потік продовжить працювати зі своїм старим, безпечним мапінгом.
        return mmap_ptr.load(std::memory_order_acquire) + offset;
    }

    uint64_t allocate_page() override {
        uint8_t* ptr = get_page(0);
        DBHeader* db_header = reinterpret_cast<DBHeader*>(ptr);
        uint64_t head_id = db_header->free_list_head;

        if (head_id != 0) {
            ptr = get_page(head_id);
            FreeListHeader* free_header = reinterpret_cast<FreeListHeader*>(ptr);

            if (free_header->count > 0) {
                free_header->count--;
                uint64_t* ids = reinterpret_cast<uint64_t*>(reinterpret_cast<uint8_t*>(free_header) + sizeof(FreeListHeader));
                return ids[free_header->count];
            } else {
                uint64_t next_head = free_header->next_page_id;
                ptr = get_page(0);
                db_header = reinterpret_cast<DBHeader*>(ptr);
                db_header->free_list_head = next_head;
                return head_id;
            }
        }

        size_t current_size = file_size.load(std::memory_order_acquire);
        uint64_t new_page_id = current_size / PAGE_SIZE;
        get_page(new_page_id);
        return new_page_id;
    }

    void free_page(uint64_t page_id) override {
        if (page_id == 0) return;

        uint8_t* ptr = get_page(0);
        DBHeader* db_header = reinterpret_cast<DBHeader*>(ptr);
        uint64_t head_id = db_header->free_list_head;

        if (head_id != 0) {
            ptr = get_page(head_id);
            FreeListHeader* free_header = reinterpret_cast<FreeListHeader*>(ptr);

            if (free_header->count < MAX_FREE_IDS) {
                uint64_t* ids = reinterpret_cast<uint64_t*>(reinterpret_cast<uint8_t*>(free_header) + sizeof(FreeListHeader));
                ids[free_header->count] = page_id;
                free_header->count++;
                return;
            }
        }

        ptr = get_page(page_id);
        FreeListHeader* new_head = reinterpret_cast<FreeListHeader*>(ptr);
        new_head->type = PageType::FREE_LIST;
        new_head->page_id = page_id;
        new_head->next_page_id = head_id;
        new_head->count = 0;

        ptr = get_page(0);
        db_header = reinterpret_cast<DBHeader*>(ptr);
        db_header->free_list_head = page_id;
    }

    void sync() override {
        uint8_t* ptr = mmap_ptr.load(std::memory_order_acquire);
        size_t size = file_size.load(std::memory_order_acquire);
        if (ptr != MAP_FAILED && ptr != nullptr) {
            msync(ptr, size, MS_SYNC);
        }
    }
};