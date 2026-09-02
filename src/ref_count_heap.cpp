
#include <cstring>
#include <unordered_set>
#include <iostream>
#include "ref_count_heap.h"
#include "mutator.h"

ConcurrentRefCountHeap::ConcurrentRefCountHeap(size_t heapSize) {
    totalSize = heapSize;
    heapStart = new char[heapSize];
    heapEnd = heapStart + heapSize;
    std::memset(heapStart, 0, heapSize);
    freeList.initialize(heapStart, totalSize);
}

ConcurrentRefCountHeap::ConcurrentRefCountHeap(char *heapFrom, const size_t heapSize) {
    free = false;
    totalSize = heapSize;
    heapStart = heapFrom;
    heapEnd = heapStart + heapSize;
    std::memset(heapStart, 0, heapSize);
    freeList.initialize(heapStart, totalSize);
}

ConcurrentRefCountHeap::~ConcurrentRefCountHeap() {
    if (free) {
        delete[] heapStart;
    }
}

Object * ConcurrentRefCountHeap::allocate(BaseType *type) {
    const size_t size = objectSize(type);
    void* mem = freeList.allocate(size);
    if (mem == nullptr) {
        return nullptr;
    }
    Object* result =  initializeObject(mem, type);
    return result;
}

void ConcurrentRefCountHeap::collect(MutatorManager &manager) {
    if (gcCount++ < FULL_GC_THRESHOLD) {
        minCollect(manager);
    } else {
        fullCollect(manager);
    }
}

static void initRoots(std::unordered_set<Object*>& roots) {
    for (const auto& m : mutators) {
        for (const Frame* f = m.frame; f != nullptr; f = f->prev) {
            for (Object* obj : f->stack) {
                if (obj) {
                    roots.insert(obj);
                }
            }
        }
    }
}

void ConcurrentRefCountHeap::minCollect(MutatorManager &manager) {
    std::cout << "[GC RefCountHeap ] Min Collect Start " << std::endl;
    manager.stopTheWorld();
    //垃圾回收时排除根节点
    std::unordered_set<Object*> roots;
    initRoots(roots);
    sweep(roots);
    manager.resumeAll();
    std::cout << "[GC RefCountHeap ] Min Collect Done " << std::endl;
}

void ConcurrentRefCountHeap::fullCollect(MutatorManager &manager) {
    std::cout << "[GC RefCountHeap ] Full Collect Start " << std::endl;
    manager.stopTheWorld();
    std::unordered_set<Object*> roots;
    initRoots(roots);
    std::stack<Object*> workList;

    //收集可能是循环引用垃圾的对象
    walkHeap([&workList,&roots](Object* obj) {
     if (obj->refCount.load() != 0 && roots.count(obj) == 0 && obj->age >= CIRCLE_GARBAGE_SWEEP_THRESHOLD) {
         workList.push(obj);
     }
    });
    //进行引用删除
    trialDelete(false,workList);
    //从里面筛选引用大于0的元素
    std::stack<Object*> tracked;
    while (!workList.empty()) {
        Object* obj = workList.top();
        workList.pop();
        if (obj->refCount > 0) {
            tracked.push(obj);
        }
    }
    //引用恢复
    trialDelete(true,tracked);

    sweep(roots);
    manager.resumeAll();
    std::cout << "[GC RefCountHeap ] Full Collect Done " << std::endl;
}

size_t ConcurrentRefCountHeap::usedBytes() {
    size_t used = 0;
    walkHeap([&used](const Object* obj) {
        used += objectSize(obj->type);
    });
    return used;
}

size_t ConcurrentRefCountHeap::totalBytes() {
    return totalSize;
}

size_t ConcurrentRefCountHeap::objectCount() {
    size_t count = 0;
    walkHeap([&count](Object*) {
        ++count;
    });
    return count;
}

std::function<void(Object *, Object **, Object *)> ConcurrentRefCountHeap::getWriteBarrier() {
    auto result = [](Object* obj, Object** ref,  Object *newVal) {
        Object* oldVal = *ref;
        if (newVal) {
            newVal->refCount.fetch_add(1);
        }
        if (oldVal) {
            oldVal->refCount.fetch_sub(1);
        }
        *ref = newVal;
    };
    return result;
}

bool ConcurrentRefCountHeap::isInHeap(const void *ptr) const {
    return ptr >= this->heapStart && ptr < this->heapEnd;
}

void ConcurrentRefCountHeap::trialDelete(bool incRef, const std::stack<Object *> &workList) const {
    //进行一次拷贝
    std::stack<Object *> worksCopy = workList;

    std::unordered_set<Object*> processedSet;

    auto preProcess = [this,&processedSet](Object* obj) {
        if (obj == nullptr || !this->isInHeap(obj)) {
            return false;
        }
        if (processedSet.count(obj)) {
            return false;
        }
        processedSet.insert(obj);
        return true;
    };

    auto fieldProcess = [&worksCopy, incRef](Object*,size_t, Object* field,bool ) {
        if (field) {
            if (incRef) {
                field->refCount.fetch_add(1);
            } else {
                field->refCount.fetch_sub(1);
            }
            worksCopy.push(field);
        }
    };
    processWorkList(worksCopy,preProcess,fieldProcess,defaultPostProcess);
}

void ConcurrentRefCountHeap::sweep(std::unordered_set<Object *> &roots) {
    std::vector<std::pair<void*,size_t>> freeBlocks;

    walkHeap([&freeBlocks,&roots](Object* obj) {
        //清理引用计数为0，且不在根节点的对象
        if (obj->refCount.load() == 0 && roots.count(obj) == 0) {
            obj->~Object();
            const size_t size = objectSize(obj->type);
            freeBlocks.emplace_back(obj,size);
            //内存区域清0，堆解析时跳过该区域
            std::memset(obj, 0, size);
        } else {
            //不需要回收的对象，年龄+1
            if (obj->age < UINT8_MAX) {
                ++obj->age;
            }
        }
    });
    freeList.batchDeallocate(freeBlocks);
    freeList.coalesce();
}
