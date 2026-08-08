#pragma once
#include "format.h"
#include <vector>
#include <cstdint>
#include <cstring>
#include <stdexcept>

struct ByteView {
    const uint8_t* data;
    size_t size;
};

struct KV {
    std::vector<uint8_t> key;
    std::vector<uint8_t> val;
};

class Node {
private:
    uint8_t* raw_data;
    NodeHeader* header;
    std::vector<size_t> entry_offsets;
    size_t child_ids_offset = 0;

    void parse_leaf_offsets() {
        size_t current_offset = sizeof(NodeHeader);
        for (uint16_t i = 0; i < header->key_count; ++i) {
            entry_offsets.push_back(current_offset);
            
            uint16_t key_len;
            memcpy(&key_len, raw_data + current_offset, sizeof(uint16_t));
            current_offset += sizeof(uint16_t) + key_len;
            
            uint16_t val_len;
            memcpy(&val_len, raw_data + current_offset, sizeof(uint16_t));
            current_offset += sizeof(uint16_t) + val_len;
        }
    }

    void parse_internal_offsets() {
        size_t current_offset = sizeof(NodeHeader);
        for (uint16_t i = 0; i < header->key_count; ++i) {
            entry_offsets.push_back(current_offset);
            
            uint16_t key_len;
            memcpy(&key_len, raw_data + current_offset, sizeof(uint16_t));
            current_offset += sizeof(uint16_t) + key_len;
        }
        child_ids_offset = current_offset;
    }

public:
    Node(uint8_t* page_data) : raw_data(page_data) {
        header = reinterpret_cast<NodeHeader*>(raw_data);
        
        if (header->type == PageType::LEAF) {
            parse_leaf_offsets();
        } else if (header->type == PageType::INTERNAL) {
            parse_internal_offsets();
        } else {
            throw std::runtime_error("Invalid node type");
        }
    }

    bool is_leaf() const { return header->type == PageType::LEAF; }
    uint16_t get_key_count() const { return header->key_count; }
    uint64_t get_page_id() const { return header->page_id; }

    ByteView get_key(uint16_t index) const {
        if (index >= header->key_count) throw std::out_of_range("Key index out of bounds");
        
        size_t offset = entry_offsets[index];
        uint16_t key_len;
        memcpy(&key_len, raw_data + offset, sizeof(uint16_t));
        return {raw_data + offset + sizeof(uint16_t), key_len};
    }

    ByteView get_value(uint16_t index) const {
        if (!is_leaf()) throw std::logic_error("Internal nodes do not have values");
        if (index >= header->key_count) throw std::out_of_range("Value index out of bounds");

        size_t offset = entry_offsets[index];
        uint16_t key_len;
        memcpy(&key_len, raw_data + offset, sizeof(uint16_t));
        size_t val_offset = offset + sizeof(uint16_t) + key_len;
        
        uint16_t val_len;
        memcpy(&val_len, raw_data + val_offset, sizeof(uint16_t));
        return {raw_data + val_offset + sizeof(uint16_t), val_len};
    }

    uint64_t get_child_id(uint16_t index) const {
        if (is_leaf()) throw std::logic_error("Leaf nodes do not have children");
        if (index > header->key_count) throw std::out_of_range("Child index out of bounds");

        size_t target_offset = child_ids_offset + (index * sizeof(uint64_t));
        uint64_t child_id;
        memcpy(&child_id, raw_data + target_offset, sizeof(uint64_t));
        return child_id;
    }

    std::vector<KV> get_all_kvs() const {
        std::vector<KV> result;
        for (uint16_t i = 0; i < get_key_count(); ++i) {
            ByteView k = get_key(i);
            ByteView v = get_value(i);
            result.push_back({
                std::vector<uint8_t>(k.data, k.data + k.size),
                std::vector<uint8_t>(v.data, v.data + v.size)
            });
        }
        return result;
    }

    std::vector<std::vector<uint8_t>> get_all_keys() const {
        std::vector<std::vector<uint8_t>> result;
        for (uint16_t i = 0; i < get_key_count(); ++i) {
            ByteView k = get_key(i);
            result.push_back(std::vector<uint8_t>(k.data, k.data + k.size));
        }
        return result;
    }

    std::vector<uint64_t> get_all_child_ids() const {
        std::vector<uint64_t> result;
        if (is_leaf()) return result;
        for (uint16_t i = 0; i <= get_key_count(); ++i) {
            result.push_back(get_child_id(i));
        }
        return result;
    }
};