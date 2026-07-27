#ifndef GC_MARK_SWEEP_HEAP_H
#define GC_MARK_SWEEP_HEAP_H

#include "heap.h"
#include "free_list.h"

class MarkSweepHeap : public Heap {
public:
    explicit MarkSweepHeap(size_t heapSize);
    ~MarkSweepHeap() override;

    MarkSweepHeap(const MarkSweepHeap&) = delete;
    MarkSweepHeap& operator=(const MarkSweepHeap&) = delete;

    Object* allocate(BaseType* type) override;
    void collect(MutatorManager& manager) override;

    [[nodiscard]] size_t usedBytes() const override;
    [[nodiscard]] size_t totalBytes() const override;
    [[nodiscard]] size_t objectCount() const override;

private:
    char* heapStart;
    char* heapEnd;
    size_t totalSize;

    FreeList freeList;

    template <typename Visitor>
    void walkHeap(Visitor visitor) const;

    void markPhase(const MutatorManager& manager);
    void markObject(Object* obj);
    void sweepPhase();
    void resetColors();

    [[nodiscard]] bool isInHeap(const void* ptr) const;

    friend class MutatorManager;
};

#endif
