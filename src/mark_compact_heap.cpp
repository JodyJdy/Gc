#include "../include/mark_compact_heap.h"

MarkCompactHeap::MarkCompactHeap(const size_t heapSize) {
    heapStart = new char[heapSize];
    heapEnd = heapStart + heapSize;
    totalSize = heapSize;
    std::memset(heapStart, 0, heapSize);
}

MarkCompactHeap::MarkCompactHeap(char *heapFrom, size_t heapSize) {
    free = false;
    heapStart = heapFrom;
    heapEnd = heapStart + heapSize;
    totalSize = heapSize;
    std::memset(heapStart, 0, heapSize);
}

MarkCompactHeap::~MarkCompactHeap() {
    if (free) {
        delete[] heapStart;
    }
}

Object *MarkCompactHeap::allocate(BaseType *type) {
    const size_t size = objectSize(type);
    if (allocSize + size > totalSize) {
        return nullptr;
    }
    //使用bump the pointer 分配内存
    const auto mem = static_cast<void *>(heapStart + allocSize);
    allocSize += size;
    return initializeObject(mem, type);
}

bool MarkCompactHeap::isInHeap(const void *ptr) const {
    const auto p = static_cast<const char *>(ptr);
    return p >= heapStart && p < heapEnd;
}


void MarkCompactHeap::markPhase(const MutatorManager &manager) const {
    std::stack<Object *> workList;
    //初始化根节点
    initRoots(workList, manager);
    auto process = [this](Object *o) {
        if (o == nullptr || !this->isInHeap(o)) {
            return false;
        }
        //如果颜色匹配直接结束
        if (!isBlack(o)) {
            markBlack(o);
            return true;
        }
        return false;
    };

    processWorkList(workList, process, workAddFieldFunc(workList));
}


void MarkCompactHeap::calForwardingAddress() const {
    //记录下一个可用的地址
    size_t available_pos = 0;
    walkHeap([this,&available_pos](Object *obj) {
        //只计算头部地址，不移动对象
        if (obj->color == ObjectColor::BLACK) {
            const size_t size = objectSize(obj->type);
            obj->forwarding = reinterpret_cast<Object *>(heapStart + available_pos);
            available_pos += size;
        }
    });
}

void MarkCompactHeap::movingPhase() {
    size_t available_pos = 0;
    //按照头部的地址将对象移动
    walkHeap([&available_pos](const Object *obj) {
        if (obj->color == ObjectColor::BLACK) {
            const size_t size = objectSize(obj->type);
            Object *forwarding = obj->forwarding;
            memcpy(forwarding, obj, size);
            forwarding->forwarding = nullptr;
            //在对象移动后，再修改颜色
            forwarding->color = ObjectColor::WHITE;
            available_pos += size;
        }
    });
    allocSize = available_pos;
}

void MarkCompactHeap::fixHeapReferences(const MutatorManager &manager) const {
    walkHeap([](Object *obj) {
        fixObjectForwarding(obj);
    });
    //修正栈中对象的引用
    fixStackForwarding(manager);
}

void MarkCompactHeap::collect(MutatorManager &manager) {
    std::cout << "[GC MarkCompact] Collecting... used=" << usedBytes()
            << "/" << totalSize << " objects=" << objectCount() << std::endl;

    manager.stopTheWorld();
    markPhase(manager);
    //标记完后，计算对象移动到的地址
    calForwardingAddress();
    fixHeapReferences(manager);
    //移动对象
    movingPhase();
    std::cout << "[GC MarkCompact] Done. used=" << usedBytes()
            << "/" << totalSize << " objects=" << objectCount() << std::endl;
    manager.resumeAll();
}

size_t MarkCompactHeap::usedBytes() {
    return allocSize;
}

size_t MarkCompactHeap::totalBytes() {
    return totalSize;
}

size_t MarkCompactHeap::objectCount() {
    size_t count = 0;
    walkHeap([&count](Object *) {
        ++count;
    });
    return count;
}


ConcurrentMarkCompactHeap::ConcurrentMarkCompactHeap(size_t heapSize) {
    heapStart = new char[heapSize];
    heapEnd = heapStart + heapSize;
    totalSize = heapSize;
    std::memset(heapStart, 0, heapSize);
}


ConcurrentMarkCompactHeap::ConcurrentMarkCompactHeap(char *heapFrom, size_t heapSize) {
    free = false;
    heapStart = heapFrom;
    heapEnd = heapStart + heapSize;
    totalSize = heapSize;
    std::memset(heapStart, 0, heapSize);
}

ConcurrentMarkCompactHeap::~ConcurrentMarkCompactHeap() {
    if (free) {
        delete[] heapStart;
    }
}

Object *ConcurrentMarkCompactHeap::allocate(BaseType *type) {
    const size_t size = objectSize(type);
    size_t old;
    //cas 分配内存
    do {
        old = allocSize.load(std::memory_order_acquire);
    } while (!allocSize.compare_exchange_weak(
        old, old + size,
        std::memory_order_release));
    if (old + size > totalSize) {
        return nullptr;
    }
    //使用bump the pointer 分配内存
    const auto mem = static_cast<void *>(heapStart + old);
    Object *result = initializeObject(mem, type);
    result->color = NEW_OBJ_COLOR;

    if (allocSize > allocReadable) {
        allocReadable = allocSize;
    }
    return setMark(result, NEW_OBJ_MARK);
}

void ConcurrentMarkCompactHeap::collect(MutatorManager &manager) {
    markPhase(manager);
    calForwardingAddress();
    movingPhase(manager);
    grayObj.clear();
    table.clear();
}

size_t ConcurrentMarkCompactHeap::usedBytes() {
    size_t used = 0;
    walkHeap(heapStart,heapStart + allocReadable,[&used](const Object *obj) {
        used += objectSize(obj->type);
    });
    return used;
}

size_t ConcurrentMarkCompactHeap::totalBytes() {
    return totalSize;
}

size_t ConcurrentMarkCompactHeap::objectCount() {
    size_t count = 0;
    walkHeap(heapStart,heapStart + allocReadable,[&count](Object *) {
        count++;
    });
    return count;
}

bool ConcurrentMarkCompactHeap::isInHeap(const void *ptr) const {
    return ptr >= heapStart && ptr < heapEnd;
}

void ConcurrentMarkCompactHeap::calForwardingAddress() {
    //记录当前可读的位置
    const size_t currentReadable = allocReadable;
    uintptr_t lastObject = 0;
    size_t lastObjSize = -1;
    size_t available_pos = 0;
    const auto startAddress = reinterpret_cast<uintptr_t>(heapStart);
    walkHeap(heapStart, heapStart + currentReadable,
             [&lastObject,&lastObjSize,&available_pos,this,startAddress](Object *obj) {
                 if (obj->color == ObjectColor::BLACK) {
                     const auto addr = reinterpret_cast<uintptr_t>(obj);
                     const size_t size = objectSize(obj->type);
                     //对于连续的两个black对象共用同一个偏移
                     if (lastObject && lastObject + lastObjSize == addr) {
                         //
                     } else {
                         //计算偏移量,一个对象移动到指定的位置，需要偏移的量
                         const size_t offset = addr - startAddress - available_pos;
                         table.address.push_back(addr - startAddress);
                         table.offsets.push_back(offset);
                     }
                     lastObject = addr;
                     lastObjSize = size;
                     available_pos += size;
                 }
             });
    table.address.push_back(reinterpret_cast<uintptr_t>(currentReadable));
    table.offsets.push_back(currentReadable - available_pos);
    gcPhase.store(MarkCompactPhase::GC_MOVING, std::memory_order_release);
}


void ConcurrentMarkCompactHeap::moveStackReference() {
    const uintptr_t start = reinterpret_cast<uintptr_t>(heapStart);
    for (const auto &m: mutators) {
        for (Frame *f = m.frame; f != nullptr; f = f->prev) {
            for (Object *&obj: f->stack) {
                if (obj != nullptr && !isMoved(obj)) {
                    const uintptr_t addr = reinterpret_cast<uintptr_t>(obj) - start;
                    const uint32_t offset = table.findOffset(addr);
                    obj = setMark(reinterpret_cast<Object *>(addr - offset + start), MOVED_MARK);
                }
            }
        }
    }

}

void ConcurrentMarkCompactHeap::moveHeapReference(char* curEnd) {

    const uintptr_t start = reinterpret_cast<uintptr_t>(heapStart);
    auto match = [](const Object*) {
        return true;
    };
    auto fieldVisitor = [start,this](Object* src, const size_t index, Object* field, const bool objField) {
        //堆遍历时， src 一定不包含 mark的,不需要执行clearMark
        if (field && !isMoved(field)) {
            Object* fieldNoMark = clearMark(field);
            const uintptr_t addr = reinterpret_cast<uintptr_t>(fieldNoMark) - start;
            const uint32_t offset = table.findOffset(addr);

            //计算field移动后的地址
            Object* movedField = setMark(reinterpret_cast<Object *>(addr - offset + start) ,MOVED_MARK);
            if (objField) {
                Object** fieldAddr =  fieldAddress(src,index);
                casWritePointer(fieldAddr,field,movedField);
            } else {
                Object** itemAddr = itemAddress(src,index);
                casWritePointer(itemAddr,field,movedField);
            }
        }
    };

    walkHeap(heapStart, curEnd, [match,fieldVisitor](Object *obj) {
        walkObjectField(false,obj,match,fieldVisitor);
    });
}

void ConcurrentMarkCompactHeap::movingPhase(MutatorManager &manager) {
    const auto startAddress = reinterpret_cast<uintptr_t>(heapStart);
    auto usedSize = 0;
    auto movingSingle = [this,startAddress,&usedSize](Object *obj) {
        if (obj->color == ObjectColor::BLACK) {
            const auto addr = reinterpret_cast<uintptr_t>(obj) - startAddress;
            const size_t size = objectSize(obj->type);
            usedSize += size;
            const auto offset = table.findOffset(addr);
            obj->color = ObjectColor::WHITE;
            if (offset == 0) {
                return;
            }
            const auto target = reinterpret_cast<Object *>(addr - offset + startAddress);
            memcpy(target, obj, size);
        }
    };
    manager.stopTheWorld();
    char *curEnd = heapStart + allocSize;
    walkHeap(heapStart, curEnd, movingSingle);
    //由于空间进行了compact,需要调整allocSize, allocReadable;
    allocSize = allocReadable = usedSize;
    moveStackReference();
    //设置新对象标记,这样标记过程中新建的对象就不会被错误处理
    NEW_OBJ_MARK = nextRoundNewObjMark();
    NEW_OBJ_COLOR = ObjectColor::WHITE;
    gcPhase = MarkCompactPhase::GC_CONCURRENT_FIX;
    //空间进行了压缩， 并发修正应用curEnd要调整
    curEnd = heapStart + allocSize;
    manager.resumeAll();
    std::cout << "[GC ConcurrentCompactHeap] Concurrent Fix" << std::endl;
    moveHeapReference(curEnd);
    //切换标记
    gcPhase = MarkCompactPhase::GC_FINISH;
    manager.stopTheWorld();
    switchMark();
    manager.resumeAll();
}

std::function<Object *(Object **)> ConcurrentMarkCompactHeap::getReadBarrier() {
    const uintptr_t start = reinterpret_cast<uintptr_t>(heapStart);

    return [this,start](Object **ref){
        if (gcPhase == MarkCompactPhase::GC_CONCURRENT_FIX) {
            if (Object* obj = *ref; obj == nullptr || isMoved(obj)) {
                return obj;
            } else {
                //对象已经移动,计算移动的地址
                const uintptr_t add = reinterpret_cast<uintptr_t>(clearMark(obj));
                obj = setMoved(reinterpret_cast<Object *>(add - table.findOffset(add - start)));
                *ref = obj;
                return obj;
            }
        }
        return *ref;
    };
}

std::function<void(Object *, Object **, Object *)> ConcurrentMarkCompactHeap::getWriteBarrier() {
    const uintptr_t start = reinterpret_cast<uintptr_t>(heapStart);
    return [this,start](Object *src, Object **ref, Object *newVal) {
        if (gcPhase.load(std::memory_order_acquire) == MarkCompactPhase::GC_CONCURRENT_MARK && *ref) {
            this->grayObj.add(*ref);
        }
        if (gcPhase == MarkCompactPhase::GC_CONCURRENT_FIX && !isMoved(src)) {
            Object *srcNoMark = clearMark(src);
            const uintptr_t add = reinterpret_cast<uintptr_t>(srcNoMark);
            Object *movNoMark = nullptr;
            movNoMark = reinterpret_cast<Object *>(add - table.findOffset(add - start));
            ref = getMovedFieldRef(srcNoMark, movNoMark, ref);
            *ref = newVal;
            return;
        }
        *ref = newVal;
    };
}

void ConcurrentMarkCompactHeap::markPhase(MutatorManager &manager) {
    //标记栈
    std::stack<Object *> workList;
    // 记录已经处理过的对象，防止标记无法结束
    std::unordered_set<Object *> processedSet;
    gcPhase.store(MarkCompactPhase::GC_INIT_MARK, std::memory_order_release);
    //初始标记 需要stop the world
    std::cout << "[GC ConcurrentCompactHeap] Init Mark Stop The World " << std::endl;
    manager.stopTheWorld();
    //初始化根节点，置灰
    initRootsColor(workList, manager, ObjectColor::GRAY);

    //开始并发标记后， 写屏障会记录变更的对象，同时新建的对象需要设置为黑色,stw结束之前进行设置
    NEW_OBJ_COLOR = ObjectColor::BLACK;
    gcPhase.store(MarkCompactPhase::GC_CONCURRENT_MARK, std::memory_order_release);
    manager.resumeAll();
    std::cout << "[GC ConcurrentCompactHeap] Concurrent Mark " << std::endl;

    //如果已经是Black了不处理
    auto preProcess = [this,&processedSet](Object *obj) {
        if (obj == nullptr) {
            return false;
        }
        //使用真实指针
        obj = clearMark(obj);

        if (!this->isInHeap(obj)) {
            return false;
        }
        if (processedSet.count(obj)) {
            return false;
        }
        const bool shouldProcess = !isBlack(obj);
        if (shouldProcess) {
            processedSet.insert(obj);
        }
        return shouldProcess;
    };
    //field置灰加入队列
    auto fieldProcess = [&workList](Object *, size_t, Object *field, bool) {
        if (field) {
            field = clearMark(field);
            markGray(field);
            workList.push(field);
        }
    };
    //所有field置灰后，设置节点为black
    auto postProcess = [](Object *obj) {
        markBlack(obj);
    };
    processWorkList(workList, preProcess, fieldProcess, postProcess);
    //stw 重新标记
    manager.stopTheWorld();
    std::cout << "[GC ConcurrentMarkCompact] Remark Mark " << std::endl;
    gcPhase.store(MarkCompactPhase::GC_REMARK, std::memory_order_release);
    //对于grayObj重新进行标记
    grayObj.forEach([&workList](Object *obj) {
        obj = clearMark(obj);
        markGray(obj);
        workList.push(obj);
    });

    initRootsColor(workList, manager, ObjectColor::GRAY);

    processWorkList(workList, preProcess, fieldProcess, postProcess);

    NEW_OBJ_COLOR = ObjectColor::BLACK;
    //标记完后，计算对象移动后的地址
    gcPhase.store(MarkCompactPhase::GC_CAL_ADDRESS, std::memory_order_release);
    manager.resumeAll();
    std::cout << "[GC ConcurrentMarkCompact] Mark Done " << std::endl;
}
