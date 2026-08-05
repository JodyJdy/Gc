#ifndef GC_MARK_COPY_HEAP_H
#define GC_MARK_COPY_HEAP_H

#include "heap.h"
#include "object.h"
#include <cstring>
#include <iostream>

class MarkCopyHeap : public Heap {
public:
    explicit MarkCopyHeap(size_t heapSize);
    explicit MarkCopyHeap(char* heapFrom,size_t heapSize);
    ~MarkCopyHeap() override;

    MarkCopyHeap(const MarkCopyHeap&) = delete;
    MarkCopyHeap& operator=(const MarkCopyHeap&) = delete;

    Object* allocate(BaseType* type) override;
    void collect(MutatorManager& manager) override;

    [[nodiscard]] bool isInHeap(const void* ptr) const;
    [[nodiscard]] size_t usedBytes() const override;
    [[nodiscard]] size_t totalBytes() const override;
    [[nodiscard]] size_t objectCount() const override;

    template <typename Visitor>
    void walkHeap(char* start,Visitor visitor) const {
        const char* end = start + semiSize;
        walkHeapRange(start,end,visitor);
    }

    void fixHeapReferences(const MutatorManager& manager) const;
    void markPhase(const MutatorManager& manager);
    void markObject(Object* obj);
    void copyPhase() const;
    //翻转from,to
    void switchHeap(){
        std::memset(fromStart,0,semiSize);
        std::swap(fromStart,toStart);
        std::swap(fromEnd,toEnd);
    }
    char* fromStart;
    char* heapStart;
    char* toStart;
private:
    char* fromEnd;
    char* toEnd;
    size_t allocSize = 0;
    //这里的堆大小是半区大小
    size_t semiSize;





    friend class MutatorManager;
};

#endif
