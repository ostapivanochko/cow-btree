// Це відлагоджувальний файл, який використовував під час написання коду проєкту, для тестування 
// дивіться README.md, а також /tests


#include <iostream>
#include <string>
#include <vector>
#include "mmap_pager.h"
#include "btree.h"

// Допоміжна функція для конвертації рядка у вектор байтів
std::vector<uint8_t> to_bytes(const std::string& str) {
    return std::vector<uint8_t>(str.begin(), str.end());
}

// Допоміжна функція для конвертації байтів назад у рядок
std::string from_bytes(const std::vector<uint8_t>& bytes) {
    return std::string(bytes.begin(), bytes.end());
}

int main() {
    std::cout << "Starting Database Engine..." << std::endl;

    try {
        MmapPager pager("test.db");
        BTree btree(pager);

        // std::cout << "Inserting data..." << std::endl;
        // btree.put(to_bytes("user:1:name"), to_bytes("Ostap"));
        // btree.put(to_bytes("user:1:role"), to_bytes("Admin"));
        // btree.put(to_bytes("user:2:name"), to_bytes("Ivan"));

        std::cout << "Reading data..." << std::endl;
        
        auto val1 = btree.get(to_bytes("user:1:name"));
        if (val1) {
            std::cout << "user:1:name -> " << from_bytes(*val1) << std::endl;
        }

        auto val2 = btree.get(to_bytes("user:2:name"));
        if (val2) {
            std::cout << "user:2:name -> " << from_bytes(*val2) << std::endl;
        }

        // auto val3 = btree.get(to_bytes("user:99:name"));
        // if (!val3) {
            // std::cout << "user:99:name -> Not found (as expected)" << std::endl;
        // }

        for (int i = 0; i < 1000; ++i) {
            std::string key = "key:" + std::to_string(i);
            std::string val = "value_data_" + std::to_string(i);
            btree.put(to_bytes(key), to_bytes(val));
        }

        // Перевіряємо, чи зберігся перший елемент
        auto first_val = btree.get(to_bytes("key:0"));
        if (first_val) {
            std::cout << "key:0 -> " << from_bytes(*first_val) << std::endl;
        }

        // Перевіряємо, чи зберігся останній елемент
        auto last_val = btree.get(to_bytes("key:999"));
        if (last_val) {
            std::cout << "key:999 -> " << from_bytes(*last_val) << std::endl;
        }

        // Перевіряємо елемент десь посередині, який гарантовано потрапив у розщеплену сторінку
        auto mid_val = btree.get(to_bytes("key:500"));
        if (mid_val) {
            std::cout << "key:500 -> " << from_bytes(*mid_val) << std::endl;
        }

    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << std::endl;
    }

    return 0;
}