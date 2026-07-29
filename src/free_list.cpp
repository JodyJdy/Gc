#include "../include/free_list.h"
#include "../include/object.h"

FreeList::FreeList() : freeList(nullptr) {
}

FreeList::~FreeList() {
    const FreeBlock* curr = freeList;
    while (curr != nullptr) {
        const FreeBlock* next = curr->next;
        delete curr;
        curr = next;
    }
    freeList = nullptr;
}

size_t FreeList::alignUp(const size_t value, const size_t alignment) {
    return ((value + alignment - 1) / alignment) * alignment;
}

char* FreeList::alignUpPtr(char* ptr, const size_t alignment) {
    const auto addr = reinterpret_cast<uintptr_t>(ptr);
    const size_t padding = ADDR_PADDING(addr);
    return ptr + padding;
}

void FreeList::initialize(char* start, const size_t totalSize, const size_t alignment) {
    char* alignedStart = alignUpPtr(start, alignment);
    const size_t usable = totalSize - (alignedStart - start);

    auto* block = new FreeBlock();
    block->start = alignedStart;
    block->size = usable;
    block->next = nullptr;
    freeList = block;
}

void* FreeList::allocate(const size_t size, const size_t alignment) {
    const size_t needed = alignUp(size, alignment);

    FreeBlock* prev = nullptr;
    FreeBlock* curr = freeList;
    while (curr != nullptr) {
        if (curr->size >= needed) {
            char* result = alignUpPtr(curr->start, alignment);
            const size_t usedBytes = result - curr->start + needed;
            if (const size_t remaining = curr->size - usedBytes; remaining >= alignment) {
                curr->start = result + needed;
                curr->size = remaining;
            } else {
                if (prev != nullptr) {
                    prev->next = curr->next;
                } else {
                    freeList = curr->next;
                }
                delete curr;
            }
            return result;
        }
        prev = curr;
        curr = curr->next;
    }
    return nullptr;
}

void FreeList::deallocate(void* ptr, const size_t size, const size_t alignment) {
    auto* block = new FreeBlock();
    block->start = static_cast<char*>(ptr);
    block->size = alignUp(size, alignment);
    block->next = nullptr;

    if (freeList == nullptr) {
        freeList = block;
        return;
    }
    //向FreeList插入内容时，保证FreeList总是有序的
    FreeBlock* prev = nullptr;
    FreeBlock* curr = freeList;
    while (curr != nullptr && curr->start < block->start) {
        prev = curr;
        curr = curr->next;
    }

    bool mergedWithPrev = false;
    if (prev != nullptr) {
        if (const char* prevEnd = prev->start + prev->size; prevEnd == block->start) {
            prev->size += block->size;
            delete block;
            block = prev;
            mergedWithPrev = true;
        } else if (prevEnd > block->start) {
            delete block;
            return;
        }
    }

    if (curr != nullptr) {
        if (const char* blockEnd = block->start + block->size; blockEnd == curr->start) {
            block->size += curr->size;
            block->next = curr->next;
            delete curr;
        } else if (blockEnd > curr->start) {
            if (!mergedWithPrev) {
                delete block;
            }
            return;
        } else {
            block->next = curr;
        }
    }

    if (!mergedWithPrev) {
        if (prev != nullptr) {
            prev->next = block;
        } else {
            freeList = block;
        }
    }
}

void FreeList::coalesce() const {
    if (freeList == nullptr) {
        return;
    }
    FreeBlock* curr = freeList;
    while (curr->next != nullptr) {
        FreeBlock* next = curr->next;
        if (const char* currEnd = curr->start + curr->size; currEnd == next->start) {
            curr->size += next->size;
            curr->next = next->next;
            delete next;
        } else if (currEnd > next->start) {
            curr->next = next->next;
            delete next;
        } else {
            curr = next;
        }
    }
}


std::vector<std::pair<char*, char*>> FreeList::usedRanges(char* heapStart,char* heapEnd) const {
    std::vector<std::pair<char*, char*>> ranges;
    char* rangeStart = heapStart;
    for (const FreeBlock* fb = this->head(); fb != nullptr; fb = fb->next) {
        char* freeStart = fb->start;
        char* freeEnd = fb->start + fb->size;
        if (rangeStart < freeStart) {
            ranges.emplace_back(rangeStart, freeStart);
        }
        rangeStart = freeEnd;
    }
    if (rangeStart < heapEnd) {
        ranges.emplace_back(rangeStart, heapEnd);
    }
    return std::move(ranges);
}
