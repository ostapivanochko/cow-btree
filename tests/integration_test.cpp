#include <iostream>
#include <cassert>
#include <string>
#include <vector>
#include <filesystem>
#include "mmap_pager.h"
#include "btree.h"

std::vector<uint8_t> to_bytes(const std::string& str) {
    return std::vector<uint8_t>(str.begin(), str.end());
}

std::string from_bytes(const std::vector<uint8_t>& bytes) {
    return std::string(bytes.begin(), bytes.end());
}

const std::string DB_FILE = "integration.db";

void test_persistence() {
    if (std::filesystem::exists(DB_FILE)) {
        std::filesystem::remove(DB_FILE);
    }

    // ФАЗА 1: Створення бази та запис даних
    {
        MmapPager pager(DB_FILE);
        BTree btree(pager);
        
        btree.put(to_bytes("hero"), to_bytes("batman"));
        btree.put(to_bytes("city"), to_bytes("gotham"));
        
        std::cout << "Data written to disk.\n";
    } // Тут об'єкти pager та btree знищуються, файл закривається

    // ФАЗА 2: Перезапуск системи та читання даних
    {
        MmapPager recovered_pager(DB_FILE);
        BTree recovered_btree(recovered_pager);
        
        auto res1 = recovered_btree.get(to_bytes("hero"));
        auto res2 = recovered_btree.get(to_bytes("city"));
        
        // Перевіряємо, чи дані пережили перезапуск
        assert(res1.has_value() && from_bytes(*res1) == "batman");
        assert(res2.has_value() && from_bytes(*res2) == "gotham");
        
        std::cout << "Data successfully recovered from disk.\n";
    }

    // Прибираємо
    std::filesystem::remove(DB_FILE);
    std::cout << "[OK] Integration Test Passed!\n";
}

int main() {
    std::cout << "Running Integration Tests...\n";
    test_persistence();
    return 0;
}