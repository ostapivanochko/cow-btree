#include <iostream>
#include <cassert>
#include <string>
#include <vector>
#include "in_memory_pager.h"
#include "btree.h"

std::vector<uint8_t> to_bytes(const std::string& str) {
    return std::vector<uint8_t>(str.begin(), str.end());
}

std::string from_bytes(const std::vector<uint8_t>& bytes) {
    return std::string(bytes.begin(), bytes.end());
}

void test_insert_and_get() {
    InMemoryPager pager;
    BTree btree(pager);
    
    btree.put(to_bytes("key1"), to_bytes("val1"));
    auto res = btree.get(to_bytes("key1"));
    
    assert(res.has_value());
    assert(from_bytes(*res) == "val1");
    std::cout << "[OK] test_insert_and_get\n";
}

void test_upsert() {
    InMemoryPager pager;
    BTree btree(pager);
    
    btree.put(to_bytes("key1"), to_bytes("val1"));
    // Перезаписуємо існуючий ключ
    btree.put(to_bytes("key1"), to_bytes("val2_updated"));
    auto res = btree.get(to_bytes("key1"));
    
    assert(res.has_value());
    assert(from_bytes(*res) == "val2_updated");
    std::cout << "[OK] test_upsert\n";
}

void test_missing_key() {
    InMemoryPager pager;
    BTree btree(pager);
    
    btree.put(to_bytes("key1"), to_bytes("val1"));
    auto res = btree.get(to_bytes("key_missing"));
    
    // Пошук відсутнього ключа має повертати nullopt
    assert(!res.has_value());
    std::cout << "[OK] test_missing_key\n";
}

void test_leaf_split_and_growth() {
    InMemoryPager pager;
    BTree btree(pager);
    
    // Вставляємо багато даних, щоб спровокувати розщеплення 
    for (int i = 0; i < 500; ++i) {
        btree.put(to_bytes("key_" + std::to_string(i)), to_bytes("val_" + std::to_string(i)));
    }
    
    auto res1 = btree.get(to_bytes("key_0"));
    auto res2 = btree.get(to_bytes("key_499"));
    auto res3 = btree.get(to_bytes("key_250"));
    
    assert(res1.has_value() && from_bytes(*res1) == "val_0");   
    assert(res2.has_value() && from_bytes(*res2) == "val_499");
    assert(res3.has_value() && from_bytes(*res3) == "val_250");
    std::cout << "[OK] test_leaf_split_and_growth\n";
}

int main() {
    std::cout << "Running Unit Tests (In-Memory)...\n";
    
    test_insert_and_get();
    test_upsert();
    test_missing_key();
    test_leaf_split_and_growth();
    
    std::cout << "All Unit Tests Passed Successfully!\n";
    return 0;
}