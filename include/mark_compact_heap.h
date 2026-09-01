#ifndef GC_MARK_COMPACT_HEAP_H
#define GC_MARK_COMPACT_HEAP_H

#include "heap.h"
#include "object.h"
#include <cstring>
#include <atomic>

#include "remembered_set.h"

class MarkCompactHeap : public Heap {
public:
    explicit MarkCompactHeap(size_t heapSize);

    explicit MarkCompactHeap(char *heapFrom, size_t heapSize);

    ~MarkCompactHeap() override;

    MarkCompactHeap(const MarkCompactHeap &) = delete;

    MarkCompactHeap &operator=(const MarkCompactHeap &) = delete;

    Object *allocate(BaseType *type) override;

    void collect(MutatorManager &manager) override;

    [[nodiscard]] size_t usedBytes() override;

    [[nodiscard]] size_t totalBytes() override;

    [[nodiscard]] size_t objectCount() override;

    [[nodiscard]] bool isInHeap(const void *ptr) const;

    void fixHeapReferences(const MutatorManager &manager) const;

    template<typename Visitor>
    void walkHeap(Visitor visitor) const {
        char *end = heapStart + allocSize;
        walkHeapRange(heapStart, end, visitor);
    }

    //计算每个对象的转发地址
    void calForwardingAddress() const;

    void movingPhase();

private:
    bool free = true;
    char *heapStart;
    char *heapEnd;

    size_t allocSize = 0;

    size_t totalSize;


    void markPhase(const MutatorManager &manager) const;

    friend class MutatorManager;
};

/**
 * 记录对象转发到的地址
 *
 *  对象  [address[i], address[i+1]), 偏移量是 offsets[i]
 */
struct ForwardingTable {
    std::vector<uintptr_t> address;
    std::vector<uint32_t> offsets;

    void clear() {
        address.clear();
        offsets.clear();
    }

    uint32_t findOffset(const uintptr_t addr) {
        if (address.size() == 1) {
            if (addr >= address[0]) {
                return offsets[0];
            }
            return 0;
        }

        const auto it = std::lower_bound(address.begin(), address.end(), addr);

        if (it == address.end()) {
            return offsets[offsets.size()-1];
        }
        if (*it <= addr) {
           return  offsets[it - address.begin()];
        }
        return offsets[it - address.begin() - 1];
    }
};

/**
 * 指针染色的两种状态
 */
constexpr uintptr_t MARK_0 = 0B01;
constexpr uintptr_t MARK_1 = 0B10;


enum class MarkCompactPhase : uint8_t {
    GC_IDLE,GC_INIT_MARK,GC_CONCURRENT_MARK, GC_REMARK, GC_CAL_ADDRESS,GC_MOVING,GC_CONCURRENT_FIX,GC_FINISH
};

/**
 * 不允许移动
 */
inline auto PINNED  = reinterpret_cast<Object *>(UINT64_MAX);
/**
 * 正在移动中
 */
inline auto MOVING  = reinterpret_cast<Object *>(UINT64_MAX - 1);

class ConcurrentMarkCompactHeap : public Heap {
public:
    explicit ConcurrentMarkCompactHeap(size_t heapSize);

    explicit ConcurrentMarkCompactHeap(char *heapFrom, size_t heapSize);

    ~ConcurrentMarkCompactHeap() override;

    ConcurrentMarkCompactHeap(const ConcurrentMarkCompactHeap &) = delete;

    ConcurrentMarkCompactHeap &operator=(const ConcurrentMarkCompactHeap &) = delete;

    Object *allocate(BaseType *type) override;

    void collect(MutatorManager &manager) override;

    [[nodiscard]] size_t usedBytes() override;

    [[nodiscard]] size_t totalBytes() override;

    [[nodiscard]] size_t objectCount() override;

    [[nodiscard]] bool isInHeap(const void *ptr) const;

    template <typename Visitor>
    void walkHeap(char* start,char* end,Visitor visitor)  {
        walkHeapRange(start,end,visitor);
    }

    //计算每个对象的转发地址
    void calForwardingAddress();

    void moveStackReference();
    void moveHeapReference(char* curEnd);

    void movingPhase(MutatorManager &manager);


    std::function<Object *(Object **)> getReadBarrier() override;

    std::function<void(Object *, Object **, Object *)> getWriteBarrier() override;
private:

    std::atomic<MarkCompactPhase> gcPhase{};
    ObjectColor NEW_OBJ_COLOR = ObjectColor::WHITE;
    ForwardingTable table;
    //指针移动后的标记
    uint16_t MOVED_MARK = MARK_0;
    uint16_t NOT_MOVED_MARK = MARK_1;

    uint16_t NEW_OBJ_MARK = NOT_MOVED_MARK;

    std::atomic<size_t> allocSize = 0;
    //表示cas 分配并初始化好内存的位置
    volatile size_t allocReadable = 0;
    //记录需要重新标记的对象
    ThreadLocalRememberedSet grayObj;
    bool free = true;
    char *heapStart;
    char *heapEnd;


    size_t totalSize;


    bool isMoved(Object *obj) const {
        return reinterpret_cast<uintptr_t>(obj) & MOVED_MARK;
    }

    /**
     * 一轮垃圾回收结束后，切换标记
     */
    void switchMark() {
        const uint16_t temp = MOVED_MARK;
        MOVED_MARK = NOT_MOVED_MARK;
        NOT_MOVED_MARK = temp;
    }

    uint16_t nextRoundNewObjMark() const {
        if (NEW_OBJ_MARK == MARK_0) {
            return MARK_1;
        }
        return MARK_0;
    }

    Object *setMoved(Object *obj) const {
        return reinterpret_cast<Object *>(reinterpret_cast<uintptr_t>(obj) | MOVED_MARK);
    }

    Object *setNotMoved(Object *obj) const {
        return reinterpret_cast<Object *>(reinterpret_cast<uintptr_t>(obj) | NOT_MOVED_MARK);
    }

    static Object* setMark(Object* obj, const uint16_t mark) {
        return reinterpret_cast<Object *>(reinterpret_cast<uintptr_t>(obj) | mark);
    }


    void markPhase( MutatorManager &manager);

    friend class MutatorManager;
};


#endif
