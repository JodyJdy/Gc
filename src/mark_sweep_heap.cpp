#include "../include/mark_sweep_heap.h"
#include <cstring>
#include <iostream>
#include <vector>

MarkSweepHeap::MarkSweepHeap(const size_t heapSize) {
    totalSize = heapSize;
    heapStart = new char[heapSize];
    heapEnd = heapStart + heapSize;
    std::memset(heapStart, 0, heapSize);
    freeList.initialize(heapStart, totalSize, OBJECT_ALIGNMENT);
}

MarkSweepHeap::~MarkSweepHeap() {
    delete[] heapStart;
}

template <typename Visitor>
void MarkSweepHeap::walkHeap(Visitor visitor) const {
    constexpr size_t align = OBJECT_ALIGNMENT;

    const std::vector<std::pair<char*, char*>> usedRanges = freeList.usedRanges(heapStart,heapEnd);

    for (auto& range : usedRanges) {
        char* start = range.first;
        char* end = range.second;
        char* cursor = start;
        while (cursor < end) {
            const auto addr = reinterpret_cast<uintptr_t>(cursor);
            const size_t padding = (align - (addr % align)) % align;
            cursor += padding;
            if (cursor >= end) {
                break;
            }
            if (auto* obj = reinterpret_cast<Object*>(cursor); obj->type != nullptr) {
                const size_t sz = objectSize(obj->type);
                visitor(obj);
                cursor += sz;
            } else {
                cursor += align;
            }
        }
    }
}

Object* MarkSweepHeap::allocate(BaseType* type) {
    const size_t size = objectSize(type);
    void* mem = freeList.allocate(size, OBJECT_ALIGNMENT);
    if (mem == nullptr) {
        return nullptr;
    }
    return initializeObject(mem, type);
}

bool MarkSweepHeap::isInHeap(const void* ptr) const {
    const auto p = static_cast<const char*>(ptr);
    return p >= heapStart && p < heapEnd;
}

void MarkSweepHeap::markObject(Object* obj) {
    if (obj == nullptr || !isInHeap(obj)) {
        return;
    }
    //如果是黑色的直接忽略，不在迭代，防止递归
    if (obj->color == ObjectColor::BLACK) {
        return;
    }
    obj->color = ObjectColor::BLACK;
    BaseType* type = obj->type;
    if (type == nullptr || type == SELF_TYPE) {
        return;
    }
    if (const auto* t = dynamic_cast<Type*>(type)) {
        for (size_t i = 0; i < t->fields.size(); ++i) {
            if (const Field* f = t->fields[i]; f == nullptr || f->storageType != POINTER) {
                continue;
            }
            if (const GcValue v = read_field(obj, i); v.type == OBJECT) {
                markObject(static_cast<Object*>(v.value.obj));
            }
        }
    } else if (const auto* a = dynamic_cast<ArrayType*>(type)) {
        if (a->elementStorageType == POINTER) {
            for (uint32_t i = 0; i < a->length; ++i) {
                if (const GcValue v = read_item(obj, i); v.type == OBJECT) {
                    markObject(static_cast<Object*>(v.value.obj));
                }
            }
        }
    }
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
            freeList.deallocate(obj, size, OBJECT_ALIGNMENT);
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

    manager.stop_the_world();
    markPhase(manager);
    sweepPhase();

    std::cout << "[GC MarkSweep] Done. used=" << usedBytes()
              << "/" << totalSize << " objects=" << objectCount() << std::endl;
    manager.resume_all();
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
