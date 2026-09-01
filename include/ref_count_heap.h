
#ifndef GC_REF_COUNT_HEAP_H
#define GC_REF_COUNT_HEAP_H
#include "free_list.h"
#include <atomic>
#include <set>
#include <unordered_set>

#include "heap.h"



class ConcurrentRefCountHeap : public Heap {
public:

    explicit ConcurrentRefCountHeap(size_t heapSize);
    explicit ConcurrentRefCountHeap(char* heapFrom,size_t heapSize);
    ~ConcurrentRefCountHeap() override;

    ConcurrentRefCountHeap(const ConcurrentRefCountHeap&) = delete;
    ConcurrentRefCountHeap& operator=(const ConcurrentRefCountHeap&) = delete;

    Object* allocate(BaseType* type) override;
    void collect(MutatorManager& manager) override;
    void minCollect(MutatorManager& manager);
    void fullCollect(MutatorManager& manager);

    [[nodiscard]] size_t usedBytes()  override;
    [[nodiscard]] size_t totalBytes()  override;
    [[nodiscard]] size_t objectCount()  override;

    std::function<void(Object *, Object **, Object *)> getWriteBarrier() override;

    [[nodiscard]] bool isInHeap(const void* ptr) const;

    template <typename Visitor>
    void walkHeap(Visitor visitor)  {
        std::vector<std::pair<char*, char*>> usedRanges = freeList.usedRanges(heapStart,heapEnd);

        for (const auto&[fst, snd] : usedRanges) {
            walkHeapRange(fst,snd,visitor);
        }
    }
private:
    bool free = true;
    char* heapStart;
    char* heapEnd;
    size_t totalSize;
    uint8_t gcCount = 0;
    ConcurrentFreeList freeList;

    // full gc 阈值
    static constexpr uint8_t FULL_GC_THRESHOLD = 5;
    //循环引用垃圾回收年龄阈值
    static  constexpr  uint8_t CIRCLE_GARBAGE_SWEEP_THRESHOLD = 1;

    void trialDelete(bool incRef, const std::stack<Object*>& workList) const;
    void sweep(std::unordered_set<Object*>& roots);

    friend class MutatorManager;
};
#endif //GC_REF_COUNT_HEAP_H
