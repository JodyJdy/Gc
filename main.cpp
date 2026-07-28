#include "include/mark_sweep_heap.h"
#include <iostream>
#include <thread>
#include <chrono>
#include <atomic>
#include <vector>

namespace {

Type* personType;
ArrayType* scoresType;
ArrayType* friendsType;
std::vector<BaseType*> allTypes;

Type* makePersonType() {
    Type* t = makeType(
        "Person",
        {makeField("active", BOOL), makeField("age", INT_32),
         makeSelfField("next")});
    allTypes.push_back(t);
    return t;
}

ArrayType* makeScoresType() {
    ArrayType* t = makeArrayType("Scores", 3, INT_16);
    allTypes.push_back(t);
    return t;
}

ArrayType* makeFriendsType(Type* pt) {
    ArrayType* t = makeArrayType("Friends", 2, OBJECT, POINTER, pt);
    allTypes.push_back(t);
    return t;
}

std::atomic<bool> running{true};

}

int main() {
    personType = makePersonType();
    scoresType = makeScoresType();
    friendsType = makeFriendsType(personType);

    constexpr size_t HEAP_SIZE = 1024 * 1024;
    MarkSweepHeap heap(HEAP_SIZE);

    std::vector<BaseType*> typePool{personType, scoresType, friendsType};
    size_t typeCursor = 0;

    auto alloc = [&heap, &typePool, &typeCursor]() -> Object* {
        BaseType* t = typePool[typeCursor % typePool.size()];
        ++typeCursor;
        Object* obj = heap.allocate(t);
        if (obj == nullptr) {
            return nullptr;
        }
        if (t == personType) {
            GcValue active{true};
            write_field(obj, 0, active);
            GcValue age{static_cast<int32_t>(rand() % 100)};
            write_field(obj, 1, age);
        } else if (t == scoresType) {
            for (uint32_t i = 0; i < 3; ++i) {
                GcValue s{static_cast<int16_t>(rand() % 101)};
                write_item(obj, i, s);
            }
        }
        return obj;
    };

    auto read_barrier = [](Object* obj) {return obj;};
    auto write_barrier = [](Object* src, size_t index, Object* dst) {
        if (src == nullptr) return;
        BaseType* type = src->type;
        if (auto* pt = dynamic_cast<Type*>(type)) {
            if (index < pt->fields.size() &&
                pt->fields[index]->storageType == POINTER) {
                GcValue v{static_cast<void*>(dst)};
                write_field(src, index, v);
            }
        } else if (auto* at = dynamic_cast<ArrayType*>(type)) {
            if (at->elementStorageType == POINTER && index < at->length) {
                GcValue v{static_cast<void*>(dst)};
                write_item(src, index, v);
            }
        }
    };

    MutatorManager manager(1, alloc, read_barrier, write_barrier);
    manager.start();

    int gc_count = 0;
    for (int i = 0; i < 10 && running.load(); ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        heap.collect(manager);
        ++gc_count;
        std::cout << "[Main] GC #" << gc_count << " completed. "
                  << "Heap used=" << heap.usedBytes() << "/" << heap.totalBytes()
                  << ", objects=" << heap.objectCount() << std::endl;
    }

    running.store(false);
    manager.stop_the_world();

    std::cout << "\n=== Final Heap State ===" << std::endl;
    std::cout << "Total GC cycles: " << gc_count << std::endl;
    std::cout << "Objects alive: " << heap.objectCount() << std::endl;
    std::cout << "Bytes used: " << heap.usedBytes() << " / " << heap.totalBytes() << std::endl;

    for (BaseType* t : allTypes) {
        if (auto* pt = dynamic_cast<Type*>(t)) {
            for (Field* f : pt->fields) {
                delete f;
            }
        }
        delete t;
    }

    return 0;
}
