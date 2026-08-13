#ifndef GC_FREE_LIST_H
#define GC_FREE_LIST_H

#include <cstddef>
#include <mutex>
#include <vector>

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

    void initialize(char* start, size_t totalSize);

    void* allocate(size_t size);

    void deallocate(void* ptr, size_t size);

    //合并FreeList
    void coalesce() const;

    /**
     * 获取heapStart -> heapEnd中被占用的区域
     * @return
     */
    std::vector<std::pair<char*, char*>> usedRanges(char* heapStart,char* heapEnd) const;

    [[nodiscard]] FreeBlock* head() const { return freeList; }

private:
    FreeBlock* freeList;
};

class ConcurrentFreeList {
public:
    ConcurrentFreeList();
    ~ConcurrentFreeList() = default;

    ConcurrentFreeList(const ConcurrentFreeList&) = delete;
    ConcurrentFreeList& operator=(const ConcurrentFreeList&) = delete;

    void initialize(char* start, size_t totalSize);

    void* allocate(size_t size);

    void deallocate(void* ptr, size_t size);
    void batchDeallocate(const std::vector<std::pair<void *, size_t>> &blocks);
    void coalesce();

    /**
     * 获取heapStart -> heapEnd中被占用的区域
     * @return
     */
    std::vector<std::pair<char*, char*>> usedRanges(char* heapStart,char* heapEnd);

    [[nodiscard]] FreeBlock* head() const { return freeList.head(); }

private:
    FreeList freeList;
    std::mutex mtx;
};

#endif
