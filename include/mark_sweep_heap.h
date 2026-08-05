#ifndef GC_MARK_SWEEP_HEAP_H
#define GC_MARK_SWEEP_HEAP_H

#include "heap.h"
#include "free_list.h"

class MarkSweepHeap : public Heap {
public:
    explicit MarkSweepHeap(size_t heapSize);
    explicit MarkSweepHeap(char* heapFrom,size_t heapSize);
    ~MarkSweepHeap() override;

    MarkSweepHeap(const MarkSweepHeap&) = delete;
    MarkSweepHeap& operator=(const MarkSweepHeap&) = delete;

    Object* allocate(BaseType* type) override;
    void collect(MutatorManager& manager) override;

    [[nodiscard]] size_t usedBytes() const override;
    [[nodiscard]] size_t totalBytes() const override;
    [[nodiscard]] size_t objectCount() const override;
    [[nodiscard]] bool isInHeap(const void* ptr) const;

    template <typename Visitor>
    void walkHeap(Visitor visitor) const {
        const std::vector<std::pair<char*, char*>> usedRanges = freeList.usedRanges(heapStart,heapEnd);

        for (const auto&[fst, snd] : usedRanges) {
            walkHeapRange(fst,snd,visitor);
        }
    }
private:
    char* heapStart;
    char* heapEnd;
    size_t totalSize;

    FreeList freeList;

    void markPhase(const MutatorManager& manager);
    void markObject(Object* obj) const;
    void sweepPhase();


    friend class MutatorManager;
};

#endif
