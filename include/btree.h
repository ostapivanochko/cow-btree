#pragma once
#include "ipager.h"
#include "node.h"
#include "node_builder.h"
#include <vector>
#include <optional>
#include <algorithm>
#include <cstring>
#include <atomic>
#include <mutex>

struct PutResult {
    uint64_t page_id;
    bool split = false;
    std::vector<uint8_t> split_key;
    uint64_t right_page_id = 0;
    std::vector<uint64_t> obsolete_pages;
};

class BTree {
private:
    IPager& pager;
    std::mutex write_mutex;
    
    // Атомарний лічильник активних читачів
    std::atomic<uint64_t> active_readers{0};
    
    // Смітник для сторінок, які чекають безпечного моменту для видалення.
    // Він захищений write_mutex, тому звичайного std::vector достатньо.
    std::vector<uint64_t> pending_free_pages;

    // Спеціальний guard для безпечного зменшення лічильника при виході з get()
    struct ReaderGuard {
        std::atomic<uint64_t>& ar;
        ReaderGuard(std::atomic<uint64_t>& ar) : ar(ar) {
            ar.fetch_add(1, std::memory_order_acquire);
        }
        ~ReaderGuard() { 
            ar.fetch_sub(1, std::memory_order_release); 
        }
    };

    int compare_keys(const ByteView& a, const std::vector<uint8_t>& b) const {
        size_t min_len = std::min(a.size, b.size());
        int cmp = memcmp(a.data, b.data(), min_len);
        if (cmp != 0) return cmp;
        if (a.size < b.size()) return -1;
        if (a.size > b.size()) return 1;
        return 0;
    }

    uint16_t find_lower_bound(const Node& node, const std::vector<uint8_t>& key) const {
        int left = 0;
        int right = node.get_key_count() - 1;
        uint16_t result = node.get_key_count();

        while (left <= right) {
            int mid = left + (right - left) / 2;
            ByteView mid_key = node.get_key(mid);
            
            if (compare_keys(mid_key, key) >= 0) {
                result = mid;
                right = mid - 1;
            } else {
                left = mid + 1;
            }
        }
        return result;
    }

    PutResult put_recursive(uint64_t node_page_id, const std::vector<uint8_t>& key, const std::vector<uint8_t>& val) {
        uint8_t* raw_page = pager.get_page(node_page_id);
        Node node(raw_page);

        if (node.is_leaf()) {
            auto entries = node.get_all_kvs();
            uint16_t idx = find_lower_bound(node, key);
            
            if (idx < entries.size() && entries[idx].key == key) {
                entries[idx].val = val; 
            } else {
                entries.insert(entries.begin() + idx, {key, val});
            }

            if (NodeBuilder::estimate_leaf_size(entries) <= PAGE_SIZE) {
                uint64_t new_page_id = pager.allocate_page();
                NodeBuilder::build_leaf(pager.get_page(new_page_id), new_page_id, entries);
                return {new_page_id, false, {}, 0, {node_page_id}};
            }

            uint16_t mid = entries.size() / 2;
            std::vector<KV> left_entries(entries.begin(), entries.begin() + mid);
            std::vector<KV> right_entries(entries.begin() + mid, entries.end());

            uint64_t left_page_id = pager.allocate_page();
            uint64_t right_page_id = pager.allocate_page();

            NodeBuilder::build_leaf(pager.get_page(left_page_id), left_page_id, left_entries);
            NodeBuilder::build_leaf(pager.get_page(right_page_id), right_page_id, right_entries);

            return {left_page_id, true, right_entries[0].key, right_page_id, {node_page_id}};
        } else {
            uint16_t idx = find_lower_bound(node, key);
            if (idx < node.get_key_count()) {
                ByteView found_key = node.get_key(idx);
                if (compare_keys(found_key, key) == 0) {
                    idx++;
                }
            }
            
            uint64_t old_child_id = node.get_child_id(idx);
            auto keys = node.get_all_keys();
            auto child_ids = node.get_all_child_ids();
            
            PutResult child_res = put_recursive(old_child_id, key, val);
            
            std::vector<uint64_t> obs = std::move(child_res.obsolete_pages);
            obs.push_back(node_page_id);
            
            if (!child_res.split) {
                child_ids[idx] = child_res.page_id;
            } else {
                child_ids[idx] = child_res.page_id;
                keys.insert(keys.begin() + idx, child_res.split_key);
                child_ids.insert(child_ids.begin() + idx + 1, child_res.right_page_id);
            }
            
            if (NodeBuilder::estimate_internal_size(keys, child_ids) <= PAGE_SIZE) {
                uint64_t new_page_id = pager.allocate_page();
                NodeBuilder::build_internal(pager.get_page(new_page_id), new_page_id, keys, child_ids);
                return {new_page_id, false, {}, 0, obs};
            }

            uint16_t mid = keys.size() / 2;
            std::vector<std::vector<uint8_t>> left_keys(keys.begin(), keys.begin() + mid);
            std::vector<std::vector<uint8_t>> right_keys(keys.begin() + mid + 1, keys.end());

            std::vector<uint64_t> left_child_ids(child_ids.begin(), child_ids.begin() + mid + 1);
            std::vector<uint64_t> right_child_ids(child_ids.begin() + mid + 1, child_ids.end());

            std::vector<uint8_t> split_key = keys[mid];

            uint64_t left_page_id = pager.allocate_page();
            uint64_t right_page_id = pager.allocate_page();

            NodeBuilder::build_internal(pager.get_page(left_page_id), left_page_id, left_keys, left_child_ids);
            NodeBuilder::build_internal(pager.get_page(right_page_id), right_page_id, right_keys, right_child_ids);

            return {left_page_id, true, split_key, right_page_id, obs};
        }
    }

public:
    BTree(IPager& p) : pager(p) {}

    std::optional<std::vector<uint8_t>> get(const std::vector<uint8_t>& key) {
        ReaderGuard guard(active_readers);

        uint8_t* header_page = pager.get_page(0);
        DBHeader* db_header = reinterpret_cast<DBHeader*>(header_page);
        
        // Обов'язкове атомарне читання ID кореня, щоб уникнути стану перегонів
        auto* atomic_root = reinterpret_cast<std::atomic<uint64_t>*>(&db_header->root_page_id);
        uint64_t current_page_id = atomic_root->load(std::memory_order_acquire);

        if (current_page_id == 0) {
            return std::nullopt;
        }

        while (true) {
            uint8_t* raw_page = pager.get_page(current_page_id);
            Node node(raw_page);

            uint16_t idx = find_lower_bound(node, key);

            if (node.is_leaf()) {
                if (idx < node.get_key_count()) {
                    ByteView found_key = node.get_key(idx);
                    if (compare_keys(found_key, key) == 0) {
                        ByteView val = node.get_value(idx);
                        return std::vector<uint8_t>(val.data, val.data + val.size);
                    }
                }
                return std::nullopt;
            } else {
                if (idx < node.get_key_count()) {
                    ByteView found_key = node.get_key(idx);
                    if (compare_keys(found_key, key) == 0) {
                        idx++;
                    }
                }
                current_page_id = node.get_child_id(idx);
            }
        }
        // Тут guard вийде за область видимості і автоматично зменшить active_readers
    }

    void put(const std::vector<uint8_t>& key, const std::vector<uint8_t>& val) {
        std::lock_guard<std::mutex> lock(write_mutex);

        uint64_t current_root_id = reinterpret_cast<DBHeader*>(pager.get_page(0))->root_page_id;
        
        if (current_root_id == 0) {
            uint64_t new_root_id = pager.allocate_page();
            uint8_t* new_page_data = pager.get_page(new_root_id);
            
            std::vector<KV> entries = {{key, val}};
            NodeBuilder::build_leaf(new_page_data, new_root_id, entries);
            
            DBHeader* fresh_header = reinterpret_cast<DBHeader*>(pager.get_page(0));
            auto* atomic_root = reinterpret_cast<std::atomic<uint64_t>*>(&fresh_header->root_page_id);
            atomic_root->store(new_root_id, std::memory_order_release);
            
            pager.sync();
            return;
        }

        PutResult res = put_recursive(current_root_id, key, val);
        
        if (res.split) {
            uint64_t new_root_id = pager.allocate_page();
            std::vector<std::vector<uint8_t>> root_keys = {res.split_key};
            std::vector<uint64_t> root_child_ids = {res.page_id, res.right_page_id};
            
            NodeBuilder::build_internal(pager.get_page(new_root_id), new_root_id, root_keys, root_child_ids);
            
            DBHeader* fresh_header = reinterpret_cast<DBHeader*>(pager.get_page(0));
            auto* atomic_root = reinterpret_cast<std::atomic<uint64_t>*>(&fresh_header->root_page_id);
            atomic_root->store(new_root_id, std::memory_order_release);
        } else {
            DBHeader* fresh_header = reinterpret_cast<DBHeader*>(pager.get_page(0));
            auto* atomic_root = reinterpret_cast<std::atomic<uint64_t>*>(&fresh_header->root_page_id);
            atomic_root->store(res.page_id, std::memory_order_release);
        }
        
        // Фіксуємо новий корінь на диску
        pager.sync();
        
        // Зберігаємо "мертві" сторінки у смітник замість негайного видалення
        for (uint64_t obs_id : res.obsolete_pages) {
            pending_free_pages.push_back(obs_id);
        }
        
        // Deferred Reclamation: Якщо зараз немає активних читачів, ми знаємо, 
        // що старі версії дерева більше ніхто не переглядає.
        if (active_readers.load(std::memory_order_acquire) == 0) {
            for (uint64_t pending_id : pending_free_pages) {
                pager.free_page(pending_id);
            }
            pending_free_pages.clear();
            pager.sync();
        }
    }
};