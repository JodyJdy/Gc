#include "../include/mark_copy_heap.h"

MarkCopyHeap::MarkCopyHeap(const size_t heapSize) {
    heapStart =  new char[heapSize];
    fromStart = heapStart;
    semiSize = heapSize / 2;
    fromEnd = fromStart + semiSize;
    toStart = fromEnd;
    toEnd = toStart + semiSize;
    std::memset(fromStart, 0, heapSize);
}
MarkCopyHeap::MarkCopyHeap(char* heapFrom,size_t heapSize){
    heapStart =  heapFrom;
    fromStart = heapStart;
    semiSize = heapSize / 2;
    fromEnd = fromStart + semiSize;
    toStart = fromEnd;
    toEnd = toStart + semiSize;
    std::memset(fromStart, 0, heapSize);
}
MarkCopyHeap::~MarkCopyHeap() {
    delete[] heapStart;
}


Object* MarkCopyHeap::allocate(BaseType* type) {
    const size_t size = objectSize(type);
    if(allocSize + size > semiSize){
        return nullptr;
    }
    //使用bump the pointer 分配内存
    const auto mem =static_cast<void *>(fromStart + allocSize);
    allocSize+= size;
    return initializeObject(mem, type);
}

bool MarkCopyHeap::isInHeap(const void* ptr) const {
    const auto p = static_cast<const char*>(ptr);
    return p >= fromStart && p < fromEnd;
}

void MarkCopyHeap::markObject(Object* obj) {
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

void MarkCopyHeap::markPhase(const MutatorManager& manager) {
    for (auto& m : manager.mutators) {
        for (const Frame* f = m.frame; f != nullptr; f = f->prev) {
            for (Object* obj : f->stack) {
                markObject(obj);
            }
        }
    }
}

void MarkCopyHeap::copyPhase() const {
    //记录下一个可用的地址
    size_t availablePos = 0;

    walkHeap(fromStart,[this,&availablePos](Object* obj) {
        //将存活的对象复制到另一个区域
        if (obj->color == ObjectColor::BLACK) {
            const size_t size = objectSize(obj->type);
            obj->color = ObjectColor::WHITE;
            obj->forwarding = reinterpret_cast<Object *>(toStart + availablePos);
            memcpy(obj->forwarding,obj,size);
            obj->forwarding->forwarding = nullptr;
            availablePos+= size;
        } 
    });
}

void MarkCopyHeap::fixHeapReferences(const MutatorManager& manager) const {
    fixStackForwarding(manager);
    //修正to区域中的引用，不应该持有from区域的引用
    walkHeap(toStart,[](Object* obj) {
        fixObjectForwarding(obj);
    });
}

void MarkCopyHeap::collect(MutatorManager& manager) {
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

size_t MarkCopyHeap::usedBytes() const {
    size_t used = 0;
    walkHeap(fromStart,[&used](const Object* obj) {
        used += objectSize(obj->type);
    });
    return used;
}

size_t MarkCopyHeap::totalBytes() const {
    return semiSize;
}

size_t MarkCopyHeap::objectCount() const {
    size_t count = 0;
    walkHeap(fromStart,[&count](Object* obj) {
        ++count;
    });
    return count;
}
