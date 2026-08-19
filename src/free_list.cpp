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


void FreeList::initialize(char* start, const size_t totalSize) {
    auto* block = new FreeBlock();
    block->start = start;
    block->size = totalSize;
    block->next = nullptr;
    freeList = block;
}

void* FreeList::allocate(const size_t size) {
    const size_t needed = SIZE_ALIGN(size);

    FreeBlock* prev = nullptr;
    FreeBlock* curr = freeList;
    while (curr != nullptr) {
        if (curr->size >= needed) {
            char* result = curr->start;
            const size_t usedBytes = needed;
            if (const size_t remaining = curr->size - usedBytes; remaining >= OBJECT_ALIGNMENT) {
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

void FreeList::deallocate(void* ptr, const size_t size) {
    auto* block = new FreeBlock();
    block->start = static_cast<char*>(ptr);
    block->size = SIZE_ALIGN(size);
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

ConcurrentFreeList::ConcurrentFreeList() {
}


void ConcurrentFreeList::initialize(char *start, const size_t totalSize) {
    std::lock_guard<std::mutex> lock_guard(this->mtx);
    this->freeList.initialize(start, totalSize);
}

void * ConcurrentFreeList::allocate(const size_t size) {
    std::lock_guard lock_guard(this->mtx);
    return this->freeList.allocate(size);
}

void ConcurrentFreeList::deallocate(void *ptr, const size_t size) {
    std::lock_guard lock_guard(this->mtx);
    this->freeList.deallocate(ptr, size);
}

void ConcurrentFreeList::batchDeallocate(const std::vector<std::pair<void *, size_t>> &blocks) {
    std::lock_guard lock_guard(this->mtx);
    for (const auto&[fst, snd] : blocks) {
        this->freeList.deallocate(fst, snd);
    }
}

void ConcurrentFreeList::coalesce()  {
    std::lock_guard lock_guard(this->mtx);
    this->freeList.coalesce();
}

std::vector<std::pair<char *, char *>> ConcurrentFreeList::usedRanges(char *heapStart, char *heapEnd)  {
    std::lock_guard lock_guard(this->mtx);
    return this->freeList.usedRanges(heapStart, heapEnd);
}

ConcurrentFreeList::ConcurrentFreeList() {
}


void ConcurrentFreeList::initialize(char *start, const size_t totalSize) {
    std::lock_guard<std::mutex> lock_guard(this->mtx);
    this->freeList.initialize(start, totalSize);
}

void * ConcurrentFreeList::allocate(const size_t size) {
    std::lock_guard lock_guard(this->mtx);
    return this->freeList.allocate(size);
}

void ConcurrentFreeList::deallocate(void *ptr, const size_t size) {
    std::lock_guard lock_guard(this->mtx);
    this->freeList.deallocate(ptr, size);
}

void ConcurrentFreeList::batchDeallocate(const std::vector<std::pair<void *, size_t>> &blocks) {
    std::lock_guard lock_guard(this->mtx);
    for (const auto&[fst, snd] : blocks) {
        this->freeList.deallocate(fst, snd);
    }
}

void ConcurrentFreeList::coalesce()  {
    std::lock_guard lock_guard(this->mtx);
    this->freeList.coalesce();
}

std::vector<std::pair<char *, char *>> ConcurrentFreeList::usedRanges(char *heapStart, char *heapEnd)  {
    std::lock_guard lock_guard(this->mtx);
    return this->freeList.usedRanges(heapStart, heapEnd);
}
