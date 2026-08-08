#pragma once
#include <cstdint>

class IPager {
public:
    virtual ~IPager() = default;
    
    // Отримати вказівник на сирі байти сторінки за її ID
    virtual uint8_t* get_page(uint64_t page_id) = 0;
    
    // Виділити нову сторінку та повернути її ID
    virtual uint64_t allocate_page() = 0;
    
    // Позначити сторінку як вільну (використовується в CoW)
    virtual void free_page(uint64_t page_id) = 0;
    
    // Примусово скинути дані на диск (якщо бекенд це підтримує)
    virtual void sync() = 0;
};