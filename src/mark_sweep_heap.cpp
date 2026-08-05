#include "../include/mark_sweep_heap.h"
#include <cstring>
#include <iostream>
#include <vector>

MarkSweepHeap::MarkSweepHeap(const size_t heapSize) {
    totalSize = heapSize;
    heapStart = new char[heapSize];
    heapEnd = heapStart + heapSize;
    std::memset(heapStart, 0, heapSize);
    freeList.initialize(heapStart, totalSize);
}

MarkSweepHeap::MarkSweepHeap(char* heapFrom,size_t heapSize){
    totalSize = heapSize;
    heapStart = heapFrom;
    heapEnd = heapStart + heapSize;
    std::memset(heapStart, 0, heapSize);
    freeList.initialize(heapStart, totalSize);
}

MarkSweepHeap::~MarkSweepHeap() {
    delete[] heapStart;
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

void MarkSweepHeap::markObject(Object* obj) const {
    auto match = [this](Object* o) {
        if (o == nullptr || !this->isInHeap(o)) {
            return false;
        }
        //如果颜色匹配直接结束，防止递归无法结束
        if (o->color != ObjectColor::BLACK) {
            o->color = ObjectColor::BLACK;
            return true;
        }
        return false;
    };
    recursiveMarkObject(obj,match);
}

void MarkSweepHeap::markPhase(const MutatorManager& manager) {
    for (auto& m : manager.mutators) {
        for (const Frame* f = m.frame; f != nullptr; f = f->prev) {
            for (Object* obj : f->stack) {
                markObject(obj);
            }
        }
    }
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

size_t MarkSweepHeap::usedBytes() const {
    size_t used = 0;
    walkHeap([&used](const Object* obj) {
        used += objectSize(obj->type);
    });
    return used;
}

size_t MarkSweepHeap::totalBytes() const {
    return totalSize;
}

size_t MarkSweepHeap::objectCount() const {
    size_t count = 0;
    walkHeap([&count](Object*) {
        ++count;
    });
    return count;
}
