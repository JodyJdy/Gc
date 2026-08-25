#ifndef GC_MARK_SWEEP_HEAP_H
#define GC_MARK_SWEEP_HEAP_H

#include <atomic>

#include "heap.h"
#include "free_list.h"
#include "remembered_set.h"

class MarkSweepHeap : public Heap {
public:
    explicit MarkSweepHeap(size_t heapSize);
    explicit MarkSweepHeap(char* heapFrom,size_t heapSize);
    ~MarkSweepHeap() override;

    MarkSweepHeap(const MarkSweepHeap&) = delete;
    MarkSweepHeap& operator=(const MarkSweepHeap&) = delete;

    Object* allocate(BaseType* type) override;
    void collect(MutatorManager& manager) override;

    void markPhase(const MutatorManager& manager) const;
    [[nodiscard]] size_t usedBytes()  override;
    [[nodiscard]] size_t totalBytes()  override;
    [[nodiscard]] size_t objectCount()  override;
    [[nodiscard]] bool isInHeap(const void* ptr) const;

    template <typename Visitor>
    void walkHeap(Visitor visitor) const {
        const std::vector<std::pair<char*, char*>> usedRanges = freeList.usedRanges(heapStart,heapEnd);

        for (const auto&[fst, snd] : usedRanges) {
            walkHeapRange(fst,snd,visitor);
        }
    }
private:
    bool free = true;
    char* heapStart;
    char* heapEnd;
    size_t totalSize;

    FreeList freeList;

    void sweepPhase();


    friend class MutatorManager;
};



enum class MarkSweepPhase : uint8_t {
    GC_IDLE,GC_INIT_MARK,GC_CONCURRENT_MARK, GC_REMARK, GC_SWEEP,GC_FINISH
};


class ConcurrentMarkSweepHeap : public Heap {
public:
    std::atomic<MarkSweepPhase> gcPhase;
    ObjectColor NEW_OBJ_COLOR = ObjectColor::WHITE;

    explicit ConcurrentMarkSweepHeap(size_t heapSize);
    explicit ConcurrentMarkSweepHeap(char* heapFrom,size_t heapSize);
    ~ConcurrentMarkSweepHeap() override;

    ConcurrentMarkSweepHeap(const ConcurrentMarkSweepHeap&) = delete;
    ConcurrentMarkSweepHeap& operator=(const ConcurrentMarkSweepHeap&) = delete;

    Object* allocate(BaseType* type) override;
    void collect(MutatorManager& manager) override;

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

    ConcurrentFreeList freeList;
    //记录需要重新标记的对象
    ThreadLocalRememberedSet grayObj;
    void markPhase(MutatorManager& manager);
    void sweepPhase();

    friend class MutatorManager;
};



#endif