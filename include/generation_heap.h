#ifndef GC_GENERATIONAL_HEAP_H
#define GC_GENERATIONAL_HEAP_H

#include "heap.h"
#include "mark_copy_heap.h"
#include "mark_compact_heap.h"
#include "remembered_set.h"

class GenerationalHeap : public Heap {
public:
    // youngSize: 年轻代大小, oldSize: 老年代大小
    explicit GenerationalHeap(size_t youngSize, size_t oldSize);
    ~GenerationalHeap() override;

    GenerationalHeap(const GenerationalHeap&) = delete;
    GenerationalHeap& operator=(const GenerationalHeap&) = delete;

    Object* allocate(BaseType* type) override;
    void collect(MutatorManager& manager) override;

    // 仅回收年轻代 (Minor GC)
    void youngCollect(MutatorManager& manager);
    // 回收两代 (Major/Full GC)
    void fullCollect(MutatorManager& manager);

    std::function<void(Object*, Object**, Object*)> getWriteBarrier() override;

    [[nodiscard]] size_t usedBytes() const override;
    [[nodiscard]] size_t totalBytes() const override;
    [[nodiscard]] size_t objectCount() const override;

    bool inHeap(const void* ptr) const;
    bool isInYoungGen(const void* ptr) const;
    bool isInOldGen(const void* ptr) const;

private:
    MarkCopyHeap* youngGen;
    MarkCompactHeap* oldGen;
    RememberedSet rememberedSet;
    char* heap;
    size_t totalSize = 0;

    void markObject(Object* obj);
    void markPhase(const MutatorManager& manager);

    // 晋升阈值：对象年龄超过此值时晋升到老年代
    static constexpr uint8_t TENURE_THRESHOLD = 3;
    // 年轻代回收次数达到此值时触发 Full GC
    static constexpr int FULL_GC_INTERVAL = 10;

    int youngCollectCount = 0;

    void fixRememberSetReferences();
    void markYoung(MutatorManager& manager);
    //是否需要将移动到老年代的对象设置为黑色
    void copyYoung(bool setBlack);

    void rebuildRememberSet();
};

#endif
