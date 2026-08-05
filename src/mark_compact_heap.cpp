#include "../include/mark_compact_heap.h"

MarkCompactHeap::MarkCompactHeap(const size_t heapSize) {
    heapStart =  new char[heapSize];
    heapEnd = heapStart + heapSize;
    totalSize = heapSize;
    std::memset(heapStart, 0, heapSize);
}

MarkCompactHeap::MarkCompactHeap(char* heapFrom,size_t heapSize){
    heapStart =  heapFrom;
    heapEnd = heapStart + heapSize;
    totalSize = heapSize;
    std::memset(heapStart, 0, heapSize);
}
MarkCompactHeap::~MarkCompactHeap() {
    delete[] heapStart;
}

Object* MarkCompactHeap::allocate(BaseType* type) {
    const size_t size = objectSize(type);
    if(allocSize + size > totalSize){
        return nullptr;
    }
    //使用bump the pointer 分配内存
    const auto mem =static_cast<void *>(heapStart + allocSize);
    allocSize+= size;
    return initializeObject(mem, type);
}

bool MarkCompactHeap::isInHeap(const void* ptr) const {
    const auto p = static_cast<const char*>(ptr);
    return p >= heapStart && p < heapEnd;
}


void MarkCompactHeap::markObject(Object* obj) {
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

void MarkCompactHeap::markPhase(const MutatorManager& manager) {
    for (auto& m : manager.mutators) {
        for (const Frame* f = m.frame; f != nullptr; f = f->prev) {
            for (Object* obj : f->stack) {
                markObject(obj);
            }
        }
    }
}
void MarkCompactHeap::calForwardingAddress(){
    //记录下一个可用的地址
    size_t available_pos = 0;
    walkHeap([this,&available_pos](Object* obj) {
        //只计算头部地址，不移动对象
        if (obj->color == ObjectColor::BLACK) {
            const size_t size = objectSize(obj->type);
            obj->forwarding = reinterpret_cast<Object *>(heapStart + available_pos);
            available_pos+= size;
        } 
    });
}

void MarkCompactHeap::movingPhase()  {
    size_t available_pos = 0;
    //按照头部的地址将对象移动
    walkHeap([&available_pos](Object* obj) {
        if (obj->color == ObjectColor::BLACK) {
            const size_t size = objectSize(obj->type);
            Object* forwarding = obj->forwarding;
            memcpy(forwarding,obj,size);
            forwarding->forwarding = nullptr;
            //在对象移动后，再修改颜色
            forwarding->color = ObjectColor::WHITE;
            available_pos+=size;
        } 
    });
    allocSize = available_pos;
}

void MarkCompactHeap::fixHeapReferences(const MutatorManager& manager) const {
    walkHeap([](Object* obj) {
         fixObjectForwarding(obj);
     });
    //修正栈中对象的引用
    fixStackForwarding(manager);
}

void MarkCompactHeap::collect(MutatorManager& manager) {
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

size_t MarkCompactHeap::usedBytes() const {
    return allocSize;
}

size_t MarkCompactHeap::totalBytes() const {
    return totalSize;
}

size_t MarkCompactHeap::objectCount() const {
    size_t count = 0;
    walkHeap([&count](Object* obj) {
        ++count;
    });
    return count;
}
