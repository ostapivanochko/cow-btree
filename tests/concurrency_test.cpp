#include <iostream>
#include <cassert>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>
#include <filesystem>
#include "mmap_pager.h"
#include "btree.h"

std::vector<uint8_t> to_bytes(const std::string& str) {
    return std::vector<uint8_t>(str.begin(), str.end());
}

std::string from_bytes(const std::vector<uint8_t>& bytes) {
    return std::string(bytes.begin(), bytes.end());
}

const std::string DB_FILE = "concurrency.db";

// Тест 1: Читачі працюють паралельно з письменником
void test_concurrent_reads_writes() {
    if (std::filesystem::exists(DB_FILE)) {
        std::filesystem::remove(DB_FILE);
    }

    std::atomic<int> successful_reads{0};

    { // Область видимості для безпечного знищення бази перед видаленням файлу
        MmapPager pager(DB_FILE);
        BTree btree(pager);
        
        std::atomic<bool> writer_finished{false};

        // Потік-письменник: постійно оновлює 100 ключів
        std::thread writer([&]() {
            for (int iteration = 0; iteration < 100; ++iteration) {
                for (int i = 0; i < 100; ++i) {
                    std::string key = "key_" + std::to_string(i);
                    std::string val = "val_" + std::to_string(i) + "_iter_" + std::to_string(iteration);
                    btree.put(to_bytes(key), to_bytes(val));
                }
            }
            writer_finished = true;
        });

        // Потоки-читачі: 4 потоки безперервно читають ці ключі
        std::vector<std::thread> readers;
        for (int r = 0; r < 4; ++r) {
            readers.emplace_back([&]() {
                while (!writer_finished) {
                    for (int i = 0; i < 100; ++i) {
                        auto res = btree.get(to_bytes("key_" + std::to_string(i)));
                        // Якщо ключ вже існує, він має коректно конвертуватися у строку
                        if (res.has_value()) {
                            std::string val = from_bytes(*res);
                            assert(val.find("val_") == 0); // Перевіряємо, що не прочитали сміття
                            successful_reads++;
                        }
                    }
                }
            });
        }

        writer.join();
        for (auto& t : readers) t.join();

        std::cout << "[OK] Concurrent Reads/Writes Passed! (Reads performed: " << successful_reads << ")\n";
    } // Тут викликаються деструктори btree та pager, файл закривається, старі мапінги звільняються

    std::filesystem::remove(DB_FILE);
}

// Тест 2: Перевірка повторного використання простору (Space Reuse)
void test_space_reuse() {
    if (std::filesystem::exists(DB_FILE)) {
        std::filesystem::remove(DB_FILE);
    }

    {
        MmapPager pager(DB_FILE);
        BTree btree(pager);
        
        // Крок 1: Заповнюємо базу початковими даними (1000 ключів)
        for (int i = 0; i < 1000; ++i) {
            btree.put(to_bytes("key_" + std::to_string(i)), to_bytes("initial_value_" + std::to_string(i)));
        }
        
        // Запам'ятовуємо розмір файлу після першого повного заповнення
        uintmax_t base_size = std::filesystem::file_size(DB_FILE);
        
        // Крок 2: Агресивно перезаписуємо ці ж ключі 50 разів
        for (int iteration = 0; iteration < 50; ++iteration) {
            for (int i = 0; i < 1000; ++i) {
                btree.put(to_bytes("key_" + std::to_string(i)), to_bytes("updated_value_" + std::to_string(iteration)));
            }
        }
        
        // Крок 3: Перевіряємо новий розмір
        uintmax_t final_size = std::filesystem::file_size(DB_FILE);
        
        // Якби Free-list не працював, розмір зріс би у 50 разів (50x). 
        // Перевіряємо, що розмір залишився в розумних межах (не більше ніж х3 від базового)
        assert(final_size <= base_size * 3);
        
        std::cout << "[OK] Space Reuse Passed! Base size: " << base_size 
                  << " bytes, Final size: " << final_size << " bytes.\n";
    }

    std::filesystem::remove(DB_FILE);
}

int main() {
    std::cout << "Running Concurrency and Space Reuse Tests...\n";
    
    test_concurrent_reads_writes();
    test_space_reuse();
    
    std::cout << "All Concurrency Tests Passed Successfully!\n";
    return 0;
}