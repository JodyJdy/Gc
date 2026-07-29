#ifndef GC_MARK_COPY_HEAP_H
#define GC_MARK_COPY_HEAP_H

#include "heap.h"
#include "object.h"
#include <cstring>
#include <iostream>

class MarkCopyHeap : public Heap {
public:
    explicit MarkCopyHeap(size_t heapSize);
    ~MarkCopyHeap() override;

    MarkCopyHeap(const MarkCopyHeap&) = delete;
    MarkCopyHeap& operator=(const MarkCopyHeap&) = delete;

    Object* allocate(BaseType* type) override;
    void collect(MutatorManager& manager) override;

    [[nodiscard]] size_t usedBytes() const override;
    [[nodiscard]] size_t totalBytes() const override;
    [[nodiscard]] size_t objectCount() const override;

private:
    char* heapStart;
    char* fromStart;
    char* fromEnd;
    char* toStart;
    char* toEnd;
    size_t allocSize = 0;
    //这里的堆大小是半区大小
    size_t semiSize;

    template <typename Visitor>
    void walkHeap(char* start,Visitor visitor) const;

    void markPhase(const MutatorManager& manager);
    void markObject(Object* obj);
    void copyPhase() const;

    [[nodiscard]] bool isInHeap(const void* ptr) const;

    //翻转from,to
    void switch_heap(){
        std::memset(fromStart,0,semiSize);
        std::swap(fromStart,toStart);
        std::swap(fromEnd,toEnd);
    }

    friend class MutatorManager;
};

#endif
