#pragma once
#include "format.h"
#include "node.h"
#include <vector>
#include <cstdint>
#include <cstring>
#include <stdexcept>

class NodeBuilder {
public:
    static size_t estimate_leaf_size(const std::vector<KV>& entries) {
        size_t size = sizeof(NodeHeader);
        for (const auto& kv : entries) {
            size += sizeof(uint16_t) + kv.key.size();
            size += sizeof(uint16_t) + kv.val.size();
        }
        return size;
    }

    static void build_leaf(uint8_t* dest, uint64_t page_id, const std::vector<KV>& entries) {
        if (estimate_leaf_size(entries) > PAGE_SIZE) {
            throw std::runtime_error("Leaf node overflow");
        }

        NodeHeader* header = reinterpret_cast<NodeHeader*>(dest);
        header->type = PageType::LEAF;
        header->page_id = page_id;
        header->key_count = entries.size();

        size_t offset = sizeof(NodeHeader);
        for (const auto& kv : entries) {
            uint16_t k_len = kv.key.size();
            memcpy(dest + offset, &k_len, sizeof(uint16_t));
            offset += sizeof(uint16_t);
            
            memcpy(dest + offset, kv.key.data(), kv.key.size());
            offset += kv.key.size();

            uint16_t v_len = kv.val.size();
            memcpy(dest + offset, &v_len, sizeof(uint16_t));
            offset += sizeof(uint16_t);
            
            memcpy(dest + offset, kv.val.data(), kv.val.size());
            offset += kv.val.size();
        }
    }

    static size_t estimate_internal_size(const std::vector<std::vector<uint8_t>>& keys, const std::vector<uint64_t>& child_ids) {
        size_t size = sizeof(NodeHeader);
        for (const auto& k : keys) {
            size += sizeof(uint16_t) + k.size();
        }
        size += child_ids.size() * sizeof(uint64_t);
        return size;
    }

    static void build_internal(uint8_t* dest, uint64_t page_id, const std::vector<std::vector<uint8_t>>& keys, const std::vector<uint64_t>& child_ids) {
        if (estimate_internal_size(keys, child_ids) > PAGE_SIZE) {
            throw std::runtime_error("Internal node overflow");
        }

        NodeHeader* header = reinterpret_cast<NodeHeader*>(dest);
        header->type = PageType::INTERNAL;
        header->page_id = page_id;
        header->key_count = keys.size();

        size_t offset = sizeof(NodeHeader);
        for (const auto& k : keys) {
            uint16_t k_len = k.size();
            memcpy(dest + offset, &k_len, sizeof(uint16_t));
            offset += sizeof(uint16_t);
            
            memcpy(dest + offset, k.data(), k.size());
            offset += k.size();
        }

        for (uint64_t cid : child_ids) {
            memcpy(dest + offset, &cid, sizeof(uint64_t));
            offset += sizeof(uint64_t);
        }
    }
};