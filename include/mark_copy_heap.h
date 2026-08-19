#ifndef GC_MARK_COPY_HEAP_H
#define GC_MARK_COPY_HEAP_H

#include <atomic>

#include "heap.h"
#include "object.h"
#include <cstring>
#include <iostream>

#include "remembered_set.h"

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
    [[nodiscard]] size_t usedBytes()  override;
    [[nodiscard]] size_t totalBytes()  override;
    [[nodiscard]] size_t objectCount()  override;

    template <typename Visitor>
    void walkHeap(char* start,Visitor visitor) const {
        const char* end = start + semiSize;
        walkHeapRange(start,end,visitor);
    }

    void fixHeapReferences(const MutatorManager& manager) const;
    void markPhase(const MutatorManager& manager) const;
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
    bool free = true;
    char* fromEnd;
    char* toEnd;
    size_t allocSize = 0;
    //这里的堆大小是半区大小
    size_t semiSize;

    friend class MutatorManager;
};

enum class MarkCopyPhase : uint8_t {
    GC_IDLE,GC_INIT_MARK,GC_CONCURRENT_MARK, GC_REMARK, GC_COPY,GC_FIX_ROOTS,GC_CONCURRENT_FIX,GC_FINISH
};

inline auto COPY_STATUS  = reinterpret_cast<Object *>(UINT64_MAX);

class ConcurrentMarkCopyHeap : public Heap {
public:
    std::atomic<MarkCopyPhase> gcPhase;
    ObjectColor NEW_OBJ_COLOR = ObjectColor::WHITE;
    explicit ConcurrentMarkCopyHeap(size_t heapSize);
    explicit ConcurrentMarkCopyHeap(char* heapFrom,size_t heapSize);
    ~ConcurrentMarkCopyHeap() override;

    ConcurrentMarkCopyHeap(const ConcurrentMarkCopyHeap&) = delete;
    ConcurrentMarkCopyHeap& operator=(const ConcurrentMarkCopyHeap&) = delete;

    //记录需要重新标记的对象
    RememberedSet grayObj;
    Object* allocate(BaseType* type) override;
    void collect(MutatorManager& manager) override;

    [[nodiscard]] bool isInFrom(const void* ptr) const;
    [[nodiscard]] bool isInTo(const void* ptr) const;
    [[nodiscard]] bool isInHeap(const void* ptr) const;
    [[nodiscard]] size_t usedBytes()  override;
    [[nodiscard]] size_t totalBytes()  override;
    [[nodiscard]] size_t objectCount()  override;

    template <typename Visitor>
    void walkHeap(char* start,char* end,Visitor visitor)  {
        walkHeapRange(start,end,visitor);
    }

    std::function<Object*(Object **)> getReadBarrier() override;

    std::function<void(Object *, Object **, Object *)> getWriteBarrier() override;

    void markPhase(MutatorManager &manager);
    void copyPhase(MutatorManager &manager) ;

    void switchHeap(){
        //需要并发修正完引用后，才能将原先的heap 置零
        std::swap(fromStart,toStart);
        std::swap(fromEnd,toEnd);
        fromAlloc = toAlloc.load();
        fromReadable = fromAlloc;
        //初始化好区域的值
        toAlloc = 0;
    }
    char* fromStart;
    char* heapStart;
    char* toStart;
private:
    bool free = true;
    char* fromEnd;
    char* toEnd;
    std::atomic<size_t> fromAlloc = 0;
    //表示cas 分配并初始化好内存的位置
    volatile size_t fromReadable = 0;
    std::atomic<size_t> toAlloc = 0;
    //这里的堆大小是半区大小
    size_t semiSize;
    std::mutex mtx;

    Object * toHeapAllocate(const size_t size);
    friend class MutatorManager;
};
#endif
