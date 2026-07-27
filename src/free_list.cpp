#include "../include/free_list.h"
#include <algorithm>
#include <vector>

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
    const size_t padding = (alignment - (addr % alignment)) % alignment;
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
    block->next = freeList;
    freeList = block;
}

void FreeList::coalesce() {
    std::vector<FreeBlock*> blocks;
    for (FreeBlock* b = freeList; b != nullptr; b = b->next) {
        blocks.push_back(b);
    }
    std::sort(blocks.begin(), blocks.end(), [](const FreeBlock* a, const FreeBlock* b) {
        return a->start < b->start;
    });
    std::vector<FreeBlock*> merged;
    for (auto & block : blocks) {
        if (merged.empty()) {
            merged.push_back(block);
            continue;
        }
        FreeBlock* last = merged.back();
        if (const char* lastEnd = last->start + last->size; lastEnd == block->start) {
            last->size += block->size;
            delete block;
        } else if (lastEnd > block->start) {
            delete block;
        } else {
            merged.push_back(block);
        }
    }
    freeList = nullptr;
    FreeBlock* tail = nullptr;
    for (FreeBlock* b : merged) {
        b->next = nullptr;
        if (tail != nullptr) {
            tail->next = b;
        } else {
            freeList = b;
        }
        tail = b;
    }
}
