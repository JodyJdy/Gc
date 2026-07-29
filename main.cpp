#include "include/mark_sweep_heap.h"
#include <iostream>
#include <thread>
#include <chrono>
#include <atomic>
#include <vector>

namespace {
Type* makePersonType() {
    Type* t = makeType(
        "Person",
        {makeField("age", INT_32),
         makeSelfField("next")});
    return t;
}

std::atomic<bool> running{true};

}

void test_mark_sweep() {
    Type* personType = makePersonType();
    constexpr size_t HEAP_SIZE = 1024 * 1024;
    MarkSweepHeap heap(HEAP_SIZE);

    auto alloc = [&heap,&personType]() -> Object* {
        Object* obj = heap.allocate(personType);
        if (obj == nullptr) {
            return nullptr;
        }
        GcValue age{(rand() % 100)};
        write_field(obj, 0, age);
        return obj;
    };

    auto read_barrier = [](Object** obj) {};
    auto write_barrier = [](Object** ref, Object* dst) {
        if (ref == nullptr) {
            return;
        }
        if (*ref == nullptr) {
            return;
        }
        *ref = dst;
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
}

int main() {
    Type* personType = makePersonType();
    constexpr size_t HEAP_SIZE = 1024 * 1024;
    MarkSweepHeap heap(HEAP_SIZE);
    auto obj1 = heap.allocate(personType);
    auto obj2 = heap.allocate(personType);
    write_field(obj1,0,GcValue(32));
    write_field(obj2,0,GcValue(34));
    auto ref = pick_random_field(obj1);
    *ref = obj2;
    obj1->print();
}
