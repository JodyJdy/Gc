#include <iostream>
#include <unordered_set>
#include "mark_copy_heap.h"
#include "mutator.h"

MarkCopyHeap::MarkCopyHeap(const size_t heapSize) {
    heapStart = new char[heapSize];
    fromStart = heapStart;
    semiSize = heapSize / 2;
    fromEnd = fromStart + semiSize;
    toStart = fromEnd;
    toEnd = toStart + semiSize;
    std::memset(fromStart, 0, heapSize);
}

MarkCopyHeap::MarkCopyHeap(char *heapFrom, const size_t heapSize) {
    free = false;
    heapStart = heapFrom;
    fromStart = heapStart;
    semiSize = heapSize / 2;
    fromEnd = fromStart + semiSize;
    toStart = fromEnd;
    toEnd = toStart + semiSize;
    std::memset(fromStart, 0, heapSize);
}

MarkCopyHeap::~MarkCopyHeap() {
    if (free) {
        delete[] heapStart;
    }
}


Object *MarkCopyHeap::allocate(BaseType *type) {
    const size_t size = objectSize(type);
    if (allocSize + size > semiSize) {
        return nullptr;
    }
    //使用bump the pointer 分配内存
    const auto mem = static_cast<void *>(fromStart + allocSize);
    allocSize += size;
    return initializeObject(mem, type);
}

bool MarkCopyHeap::isInHeap(const void *ptr) const {
    const auto p = static_cast<const char *>(ptr);
    return p >= fromStart && p < fromEnd;
}


void MarkCopyHeap::markPhase(const MutatorManager &manager) const {
    std::stack<Object *> workList;
    //初始化根节点
    initRoots(workList);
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

void MarkCopyHeap::copyPhase() const {
    //记录下一个可用的地址
    size_t availablePos = 0;

    walkHeap(fromStart, [this,&availablePos](Object *obj) {
        //将存活的对象复制到另一个区域
        if (obj->color == ObjectColor::BLACK) {
            const size_t size = objectSize(obj->type);
            obj->color = ObjectColor::WHITE;
            obj->forwarding = reinterpret_cast<Object *>(toStart + availablePos);
            memcpy(obj->forwarding.load(std::memory_order_acquire), obj, size);
            obj->forwarding.load(std::memory_order_acquire)->forwarding = nullptr;
            availablePos += size;
        }
    });
}


void MarkCopyHeap::fixHeapReferences(const MutatorManager &manager) const {
    fixStackForwarding(manager);
    //修正to区域中的引用，不应该持有from区域的引用
    walkHeap(toStart, [](Object *obj) {
        fixObjectForwarding(obj);
    });
}

void MarkCopyHeap::collect(MutatorManager &manager) {
    std::cout << "[GC MarkCopy] Collecting... used=" << usedBytes()
            << "/" << semiSize << " objects=" << objectCount() << std::endl;

    manager.stopTheWorld();
    markPhase(manager);
    copyPhase();
    fixHeapReferences(manager);
    switchHeap();
    std::cout << "[GC MarkCopy] Done. used=" << usedBytes()
            << "/" << semiSize << " objects=" << objectCount() << std::endl;
    manager.resumeAll();
}

size_t MarkCopyHeap::usedBytes() {
    size_t used = 0;
    walkHeap(fromStart, [&used](const Object *obj) {
        used += objectSize(obj->type);
    });
    return used;
}

size_t MarkCopyHeap::totalBytes() {
    return semiSize;
}

size_t MarkCopyHeap::objectCount() {
    size_t count = 0;
    walkHeap(fromStart, [&count](Object *) {
        ++count;
    });
    return count;
}


ConcurrentMarkCopyHeap::ConcurrentMarkCopyHeap(size_t heapSize) {
    heapStart = new char[heapSize];
    fromStart = heapStart;
    semiSize = heapSize / 2;
    fromEnd = fromStart + semiSize;
    toStart = fromEnd;
    toEnd = toStart + semiSize;
    std::memset(fromStart, 0, heapSize);
}

ConcurrentMarkCopyHeap::ConcurrentMarkCopyHeap(char *heapFrom, const size_t heapSize) {
    free = false;
    heapStart = heapFrom;
    fromStart = heapStart;
    semiSize = heapSize / 2;
    fromEnd = fromStart + semiSize;
    toStart = fromEnd;
    toEnd = toStart + semiSize;
    std::memset(fromStart, 0, heapSize);
}

ConcurrentMarkCopyHeap::~ConcurrentMarkCopyHeap() {
    if (free) {
        delete[] heapStart;
    }
}

Object *ConcurrentMarkCopyHeap::allocate(BaseType *type) {
    const size_t size = objectSize(type);
    size_t old;
    //cas 分配内存
    do {
        old = fromAlloc.load(std::memory_order_acquire);
    } while (!fromAlloc.compare_exchange_weak(
        old, old + size,
        std::memory_order_release));
    if (old + size > semiSize) {
        return nullptr;
    }
    //使用bump the pointer 分配内存
    const auto mem = static_cast<void *>(fromStart + old);
    Object *result = initializeObject(mem, type);
    result->color = NEW_OBJ_COLOR;
    //未copy的对象，forward指向自身
    result->forwarding = result;

    if (fromAlloc > fromReadable) {
        fromReadable = fromAlloc;
    }

    return result;
}

Object *ConcurrentMarkCopyHeap::toHeapAllocate(const size_t size) {
    size_t old;
    //cas 分配内存
    do {
        old = toAlloc.load(std::memory_order_acquire);
    } while (!toAlloc.compare_exchange_weak(
        old, old + size,
        std::memory_order_release));
    if (old + size > semiSize) {
        return nullptr;
    }
    //不需要进行初始化
    const auto mem = static_cast<void *>(toStart + old);
    return static_cast<Object *>(mem);
}



void ConcurrentMarkCopyHeap::collect(MutatorManager &manager) {
    std::cout << "[GC Concurrent MarkCopy] Collecting... used=" << usedBytes()
           << "/" << semiSize << " objects=" << objectCount() << std::endl;
    markPhase(manager);
    copyPhase(manager);

    grayObj.clear();

    std::cout << "[GC Concurrent MarkCopy] Done. used=" << usedBytes()
            << "/" << semiSize << " objects=" << objectCount() << std::endl;
}

bool ConcurrentMarkCopyHeap::isInFrom(const void *ptr) const {
    const auto p = static_cast<const char *>(ptr);
    return p >= fromStart && p < fromEnd;
}

bool ConcurrentMarkCopyHeap::isInTo(const void *ptr) const {
    const auto p = static_cast<const char *>(ptr);
    return p >= toStart && p < toEnd;
}

bool ConcurrentMarkCopyHeap::isInHeap(const void *ptr) const {
    const auto p = static_cast<const char *>(ptr);
    return p >= heapStart && p < heapStart + semiSize * 2;
}

size_t ConcurrentMarkCopyHeap::usedBytes() {
    size_t used = 0;
    walkHeap(fromStart,fromStart + fromReadable,[&used](const Object *obj) {
        used += objectSize(obj->type);
    });
    return used;
}

size_t ConcurrentMarkCopyHeap::totalBytes() {
    return semiSize;
}

size_t ConcurrentMarkCopyHeap::objectCount() {
    size_t count = 0;
    walkHeap(fromStart,fromStart + fromReadable, [&count](Object *) {
        ++count;
    });
    return count;
}

std::function<Object*(Object **)> ConcurrentMarkCopyHeap::getReadBarrier() {
    return [this](Object **ref) {
        if (ref == nullptr) {
            return static_cast<Object *>(nullptr);
        }
        Object *obj = *ref;
        if (!obj) {
            return static_cast<Object *>(nullptr);
        }
        //读屏障需要等待对象拷贝完成
        if (this->gcPhase == MarkCopyPhase::GC_COPY) {
            if (const Object *forwarding = obj->forwarding; forwarding == obj && obj->forwarding.compare_exchange_strong(obj,COPY_STATUS)) {
                const size_t size = objectSize(obj->type);
                Object* target = toHeapAllocate(size);
                memcpy(target, obj, size);
                target->forwarding = target;
                target->color = ObjectColor::WHITE;
                //拷贝完成,原子更新 forwarding
                obj->forwarding.store(target,std::memory_order_release);
            } else if (forwarding == COPY_STATUS) {
                //等待对象拷贝完成
                waitObjForwardNotIs(obj,COPY_STATUS);
            }
        }
        return obj->forwarding.load(std::memory_order_acquire);
    };
}

std::function<void(Object *, Object **, Object *)> ConcurrentMarkCopyHeap::getWriteBarrier() {
    auto result = [this](Object* obj, Object** ref,  Object *newVal) {
        // 并发标记期间创建的新对象 一定是 黑色的，不用担心 漏标
        //为了保证标记一开始确定可达的对象还是可达，要记录引用的旧对象
        // 逻辑是 SATB (snapshot at the beginning)
        if (gcPhase.load(std::memory_order_acquire) == MarkCopyPhase::GC_CONCURRENT_MARK && *ref){
            this->grayObj.add(*ref);
        }
        //执行了拷贝,获取拷贝到的的field地址
        if (const Object* forwarding = this->getReadBarrier()(&obj); forwarding != obj) {
            ref = getForwardingFieldRef(obj,ref);
        }
        *ref = newVal;
    };
    return result;
}

void ConcurrentMarkCopyHeap::markPhase(MutatorManager &manager) {
    //标记栈
    std::stack<Object *> workList;
    // 记录已经处理过的对象，防止标记无法结束
    std::unordered_set<Object *> processedSet;
    gcPhase.store(MarkCopyPhase::GC_INIT_MARK, std::memory_order_release);
    //初始标记 需要stop the world
    std::cout << "[GC ConcurrentMarkCopyHeap] Init Mark Stop The World " << std::endl;
    manager.stopTheWorld();
    //初始化根节点，置灰
    initRootsColor(workList, ObjectColor::GRAY);

    //开始并发标记后， 写屏障会记录变更的对象，同时新建的对象需要设置为黑色,stw结束之前进行设置
    NEW_OBJ_COLOR = ObjectColor::BLACK;
    gcPhase.store(MarkCopyPhase::GC_CONCURRENT_MARK, std::memory_order_release);
    manager.resumeAll();

    std::cout << "[GC ConcurrentMarkCopyHeap] Concurrent Mark " << std::endl;

    //如果已经是Black了不处理
    auto preProcess = [this,&processedSet](Object *obj) {
        if (obj == nullptr || !this->isInFrom(obj)) {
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
    auto fieldProcess = [&workList](Object *,char*,BaseType*, size_t, Object *field, bool) {
        if (field) {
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
    std::cout << "[GC ConcurrentMarkSweep] Remark Mark " << std::endl;
    gcPhase.store(MarkCopyPhase::GC_REMARK, std::memory_order_release);

    //对于grayObj重新进行标记
    grayObj.forEach([&workList](Object *obj) {
        markGray(obj);
        workList.push(obj);
    });
    //栈会发生变化，需要重新扫描，栈中内容发生变化时，并不应用写屏障, write_obj_field时才会
    //应用，所以这里进行修正
    initRootsColor(workList, ObjectColor::GRAY);

    processWorkList(workList, preProcess, fieldProcess, postProcess);
    //标记完后，进入并发copy阶段
    gcPhase.store(MarkCopyPhase::GC_COPY, std::memory_order_release);
    manager.resumeAll();
    std::cout << "[GC ConcurrentMarkCopyHeap] Mark Done " << std::endl;

}

void ConcurrentMarkCopyHeap::copyPhase(MutatorManager &manager) {
    //记录处理过的最大的对象地址
    auto maxObj = fromStart + fromReadable;

    auto copy_single = [this](Object *obj) {
        //将存活的对象复制到另一个区域
        if (obj->color == ObjectColor::BLACK) {
            const size_t size = objectSize(obj->type);
            obj->color = ObjectColor::WHITE;
            //正在拷贝中，或者已经被拷贝过，跳过
            // cas 设置对象状态为拷贝中
            if (!obj->forwarding.compare_exchange_strong(obj,COPY_STATUS)) {
                return;
            }
            Object* target = toHeapAllocate(size);
            memcpy(target, obj, size);
            target->forwarding = target;
            //拷贝完成,原子更新 forwarding
            obj->forwarding.store(target,std::memory_order_release);
        }
    };
    walkHeap(fromStart, maxObj, copy_single);

    //进行增量处理，处理完后，进入stop，再次处理增量
    char *curEnd = fromStart + fromReadable;
    while (maxObj < curEnd) {
        walkHeap(maxObj, curEnd, copy_single);
        maxObj = curEnd;
        curEnd = fromStart + fromReadable;
    }

    //增量处理完成后，stop the world， 从发起->stw期间还可能新创建对象，需要最后进行一次增量处理
    //由于mutator自已检查并进入 stop状态，stw时一定不存在copying对象的mutator!!!
    manager.stopTheWorld();
    curEnd = fromStart + fromAlloc;
    if (maxObj < curEnd) {
        walkHeap(maxObj, curEnd, copy_single);
    }

    std::cout << "[GC ConcurrentMarkSweep] Fix References " << std::endl;
    //需要修正 roots, 反转 heap!!!!!!!!，这样才可以后续并行的修正引用
    fixStackForwarding(manager);
    switchHeap();
    NEW_OBJ_COLOR = ObjectColor::WHITE;
    gcPhase = MarkCopyPhase::GC_CONCURRENT_FIX;
    curEnd =  fromStart +  fromAlloc;
    manager.resumeAll();
    //并发修正引用，这里不需要处理增量 对象中的field，因为读/写屏障保障了不会引用到old区域的对象
    walkHeap(fromStart,curEnd ,[](Object *obj) {
        fixObjectForwarding(obj);
    });
    //由于已经进行了翻转，这里to区域为0
    std::memset(toStart,0,semiSize);
    gcPhase = MarkCopyPhase::GC_FINISH;
}
