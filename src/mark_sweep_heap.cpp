#include <cstring>
#include <iostream>
#include <vector>

#include "mark_sweep_heap.h"
#include "mutator.h"

MarkSweepHeap::MarkSweepHeap(const size_t heapSize) {
    totalSize = heapSize;
    heapStart = new char[heapSize];
    heapEnd = heapStart + heapSize;
    std::memset(heapStart, 0, heapSize);
    freeList.initialize(heapStart, totalSize);
}

MarkSweepHeap::MarkSweepHeap(char* heapFrom,size_t heapSize){
    free = false;
    totalSize = heapSize;
    heapStart = heapFrom;
    heapEnd = heapStart + heapSize;
    std::memset(heapStart, 0, heapSize);
    freeList.initialize(heapStart, totalSize);
}

MarkSweepHeap::~MarkSweepHeap() {
    if (free) {
        delete[] heapStart;
    }
}

Object* MarkSweepHeap::allocate(BaseType* type) {
    const size_t size = objectSize(type);
    void* mem = freeList.allocate(size);
    if (mem == nullptr) {
        return nullptr;
    }
    return initializeObject(mem, type);
}

bool MarkSweepHeap::isInHeap(const void* ptr) const {
    const auto p = static_cast<const char*>(ptr);
    return p >= heapStart && p < heapEnd;
}

void MarkSweepHeap::markPhase(const MutatorManager& manager) const {
    std::stack<Object*> workList;
    //初始化根节点
    initRoots(workList);

    auto process = [this](Object* o) {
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
    processWorkList(workList,process,workAddFieldFunc(workList));
}

void MarkSweepHeap::sweepPhase() {
    walkHeap([this](Object* obj) {
        if (obj->color != ObjectColor::BLACK) {
            obj->~Object();
            const size_t size = objectSize(obj->type);
            freeList.deallocate(obj, size);
            //内存区域清0，堆解析时跳过该区域
            std::memset(obj, 0, size);
        } else {
            obj->color = ObjectColor::WHITE;
        }
    });
    freeList.coalesce();
}




void MarkSweepHeap::collect(MutatorManager& manager) {
    std::cout << "[GC MarkSweep] Collecting... used=" << usedBytes()
              << "/" << totalSize << " objects=" << objectCount() << std::endl;

    manager.stopTheWorld();
    markPhase(manager);
    sweepPhase();


    std::cout << "[GC MarkSweep] Done. used=" << usedBytes()
              << "/" << totalSize << " objects=" << objectCount() << std::endl;
    manager.resumeAll();
}

size_t MarkSweepHeap::usedBytes()  {
    size_t used = 0;
    walkHeap([&used](const Object* obj) {
        used += objectSize(obj->type);
    });
    return used;
}

size_t MarkSweepHeap::totalBytes()  {
    return totalSize;
}

size_t MarkSweepHeap::objectCount()  {
    size_t count = 0;
    walkHeap([&count](Object*) {
        ++count;
    });
    return count;
}


ConcurrentMarkSweepHeap::ConcurrentMarkSweepHeap(const size_t heapSize) {
    totalSize = heapSize;
    heapStart = new char[heapSize];
    heapEnd = heapStart + heapSize;
    std::memset(heapStart, 0, heapSize);
    freeList.initialize(heapStart, totalSize);
}

ConcurrentMarkSweepHeap::ConcurrentMarkSweepHeap(char *heapFrom, size_t heapSize) {
    free = false;
    totalSize = heapSize;
    heapStart = heapFrom;
    heapEnd = heapStart + heapSize;
    std::memset(heapStart, 0, heapSize);
    freeList.initialize(heapStart, totalSize);
}

ConcurrentMarkSweepHeap::~ConcurrentMarkSweepHeap() {
    if (free) {
        delete[] heapStart;
    }
}

Object * ConcurrentMarkSweepHeap::allocate(BaseType *type) {
    const size_t size = objectSize(type);
    void* mem = freeList.allocate(size);
    if (mem == nullptr) {
        return nullptr;
    }
    Object* result =  initializeObject(mem, type);
    //并发标记期间新建的对象是 BLACK的
    result->color = NEW_OBJ_COLOR;
    return result;
}

void ConcurrentMarkSweepHeap::collect(MutatorManager &manager) {
    std::cout << "[GC ConcurrentMarkSweep] Collect Start " << std::endl;
    markPhase(manager);
    sweepPhase();
    gcPhase.store(MarkSweepPhase::GC_FINISH,std::memory_order_release);
    grayObj.clear();
    std::cout << "[GC ConcurrentMarkSweep] Collect Done " << std::endl;
}

size_t ConcurrentMarkSweepHeap::usedBytes()  {
    size_t used = 0;
    walkHeap([&used](const Object* obj) {
        used += objectSize(obj->type);
    });
    return used;
}

size_t ConcurrentMarkSweepHeap::totalBytes()  {
    return totalSize;
}

size_t ConcurrentMarkSweepHeap::objectCount()  {
    size_t count = 0;
    walkHeap([&count](Object*) {
        ++count;
    });
    return count;
}



bool ConcurrentMarkSweepHeap::isInHeap(const void *ptr) const {
    return ptr >= this->heapStart && ptr < this->heapEnd;
}

void ConcurrentMarkSweepHeap::markPhase(MutatorManager &manager) {
    //标记栈
    std::stack<Object*> workList;
    // 记录已经处理过的对象，防止标记无法结束
    std::unordered_set<Object*> processedSet;
    gcPhase.store(MarkSweepPhase::GC_INIT_MARK,std::memory_order_release);
    //初始标记 需要stop the world
    std::cout << "[GC ConcurrentMarkSweep] Init Mark Stop The World " << std::endl;
    manager.stopTheWorld();
    //初始化根节点，置灰
    initRootsColor(workList,ObjectColor::GRAY);

    //开始并发标记后， 写屏障会记录变更的对象，同时新建的对象需要设置为黑色,stw结束之前进行设置
    NEW_OBJ_COLOR = ObjectColor::BLACK;
    gcPhase.store(MarkSweepPhase::GC_CONCURRENT_MARK,std::memory_order_release);
    manager.resumeAll();

    std::cout << "[GC ConcurrentMarkSweep] Concurrent Mark " << std::endl;

    //如果已经是Black了不处理
    auto preProcess = [this,&processedSet](Object* obj) {
        if (obj == nullptr || !this->isInHeap(obj)) {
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
    auto fieldProcess = [&workList](Object*,char*,BaseType*,size_t, Object* field,bool ) {
        if (field) {
            markGray(field);
            workList.push(field);
        }
    };
    //所有field置灰后，设置节点为black
    auto postProcess =[](Object* obj) {
        markBlack(obj);
    };
    processWorkList(workList,preProcess,fieldProcess,postProcess);

    //stw 重新标记
    manager.stopTheWorld();
    std::cout << "[GC ConcurrentMarkSweep] Remark Mark " << std::endl;
    gcPhase.store(MarkSweepPhase::GC_REMARK,std::memory_order_release);

    //对于grayObj重新进行标记
    grayObj.forEach([&workList](Object* obj) {
        markGray(obj);
        workList.push(obj);
    });
    //栈会发生变化，需要重新扫描，栈中内容发生变化时，并不应用写屏障, write_obj_field时才会
    //应用，所以这里进行修正
    initRootsColor(workList,ObjectColor::GRAY);

    processWorkList(workList,preProcess,fieldProcess,postProcess);
    //标记完后，进入并发sweep阶段
    gcPhase.store(MarkSweepPhase::GC_SWEEP,std::memory_order_release);
    manager.resumeAll();
}



void ConcurrentMarkSweepHeap::sweepPhase() {

    std::vector<std::pair<void*,size_t>> freeBlocks;

    walkHeap([&freeBlocks](Object* obj) {
        if (obj->color != ObjectColor::BLACK) {
            obj->~Object();
            const size_t size = objectSize(obj->type);
            freeBlocks.emplace_back(obj,size);
            //内存区域清0，堆解析时跳过该区域
            std::memset(obj, 0, size);
        }
    });
    freeList.batchDeallocate(freeBlocks);
    freeList.coalesce();
    //一定要并发清除后，再更改新对象的标记，不然会清除期间创建的新对象
    NEW_OBJ_COLOR = ObjectColor::WHITE;
    //统一修正颜色
    walkHeap([](Object* obj) {
        obj->color = ObjectColor::WHITE;
    });
}

std::function<void(Object *, Object **, Object *)> ConcurrentMarkSweepHeap::getWriteBarrier() {
    auto result = [this](Object* obj, Object** ref,  Object *newVal) {
        // 并发标记期间创建的新对象 一定是 黑色的，不用担心 漏标
        //为了保证标记一开始确定可达的对象还是可达，要记录引用的旧对象
        // 逻辑是 SATB (snapshot at the beginning)
        if (gcPhase.load(std::memory_order_acquire) == MarkSweepPhase::GC_CONCURRENT_MARK && *ref) {
            this->grayObj.add(*ref);
        }
        *ref = newVal;
    };
    return result;
}
