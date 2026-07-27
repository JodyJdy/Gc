#include "../include/mark_sweep_heap.h"
#include <cstring>
#include <iostream>

MarkSweepHeap::MarkSweepHeap(size_t heapSize) {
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
    char* cursor = heapStart;
    constexpr size_t align = OBJECT_ALIGNMENT;
    while (cursor < heapEnd) {
        const auto addr = reinterpret_cast<uintptr_t>(cursor);
        const size_t padding = (align - (addr % align)) % align;
        cursor += padding;
        if (cursor >= heapEnd) {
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

Object* MarkSweepHeap::allocate(BaseType* type) {
    const size_t size = objectSize(type);
    void* mem = freeList.allocate(size, OBJECT_ALIGNMENT);
    if (mem == nullptr) {
        return nullptr;
    }
    return initializeObject(mem, type);
}

bool MarkSweepHeap::isInHeap(const void* ptr) const {
    const char* p = static_cast<const char*>(ptr);
    return p >= heapStart && p < heapEnd;
}

void MarkSweepHeap::markObject(Object* obj) {
    if (obj == nullptr || !isInHeap(obj)) {
        return;
    }
    if (obj->color == ObjectColor::BLACK) {
        return;
    }
    obj->color = ObjectColor::BLACK;
    BaseType* type = obj->type;
    if (type == nullptr || type == SELF_TYPE) {
        return;
    }
    if (auto* t = dynamic_cast<Type*>(type)) {
        for (size_t i = 0; i < t->fields.size(); ++i) {
            Field* f = t->fields[i];
            if (f == nullptr || f->storageType != POINTER) {
                continue;
            }
            GcValue v = read_field(obj, i);
            if (v.type == OBJECT) {
                markObject(static_cast<Object*>(v.value.obj));
            }
        }
    } else if (auto* a = dynamic_cast<ArrayType*>(type)) {
        if (a->elementStorageType == POINTER) {
            for (uint32_t i = 0; i < a->length; ++i) {
                GcValue v = read_item(obj, i);
                if (v.type == OBJECT) {
                    markObject(static_cast<Object*>(v.value.obj));
                }
            }
        }
    }
}

void MarkSweepHeap::markPhase(const MutatorManager& manager) {
    for (auto& m : manager.mutators) {
        for (Frame* f = m.frame; f != nullptr; f = f->prev) {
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
        } else {
            obj->color = ObjectColor::WHITE;
        }
    });
    freeList.coalesce();
}

void MarkSweepHeap::resetColors() {
    walkHeap([](Object* obj) {
        obj->color = ObjectColor::WHITE;
    });
}

void MarkSweepHeap::collect(MutatorManager& manager) {
    std::cout << "[GC MarkSweep] Collecting... used=" << usedBytes()
              << "/" << totalSize << " objects=" << objectCount() << std::endl;

    manager.stop_the_world();
    resetColors();
    markPhase(manager);
    sweepPhase();

    std::cout << "[GC MarkSweep] Done. used=" << usedBytes()
              << "/" << totalSize << " objects=" << objectCount() << std::endl;
    manager.resume_all();
}

size_t MarkSweepHeap::usedBytes() const {
    size_t used = 0;
    walkHeap([&used](Object* obj) {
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
