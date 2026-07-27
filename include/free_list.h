#ifndef GC_FREE_LIST_H
#define GC_FREE_LIST_H

#include <cstddef>

struct FreeBlock {
    char* start;
    size_t size;
    FreeBlock* next;
};

class FreeList {
public:
    FreeList();
    ~FreeList();

    FreeList(const FreeList&) = delete;
    FreeList& operator=(const FreeList&) = delete;

    void initialize(char* start, size_t totalSize, size_t alignment);

    void* allocate(size_t size, size_t alignment);

    void deallocate(void* ptr, size_t size, size_t alignment);

    void coalesce();

    [[nodiscard]] FreeBlock* head() const { return freeList; }

private:
    FreeBlock* freeList;

    static size_t alignUp(size_t value, size_t alignment);
    static char* alignUpPtr(char* ptr, size_t alignment);
};

#endif
