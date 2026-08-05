#ifndef GC_MARK_COMPACT_HEAP_H
#define GC_MARK_COMPACT_HEAP_H

#include "heap.h"
#include "object.h"
#include <cstring>
#include <iostream>

class MarkCompactHeap : public Heap {
public:
    explicit MarkCompactHeap(size_t heapSize);
    explicit MarkCompactHeap(char* heapFrom,size_t heapSize);
    ~MarkCompactHeap() override;

    MarkCompactHeap(const MarkCompactHeap&) = delete;
    MarkCompactHeap& operator=(const MarkCompactHeap&) = delete;

    Object* allocate(BaseType* type) override;
    void collect(MutatorManager& manager) override;

    [[nodiscard]] size_t usedBytes() const override;
    [[nodiscard]] size_t totalBytes() const override;
    [[nodiscard]] size_t objectCount() const override;
    [[nodiscard]] bool isInHeap(const void* ptr) const;
    void fixHeapReferences(const MutatorManager& manager) const;

    template <typename Visitor>
    void walkHeap(Visitor visitor) const {
        char* end = heapStart + allocSize;
        walkHeapRange(heapStart,end,visitor);
    }

    //计算每个对象的转发地址
    void calForwardingAddress();
    void movingPhase();
private:
    char* heapStart;
    char* heapEnd;
  
    size_t allocSize = 0;

    size_t totalSize;


    void markPhase(const MutatorManager& manager);
    void markObject(Object* obj);

    friend class MutatorManager;
};

#endif
