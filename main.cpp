#include "include/mark_sweep_heap.h"
#include <iostream>
#include <thread>
#include <chrono>
#include <atomic>
#include <cstring>
#include <vector>

#include "mark_compact_heap.h"
#include "mark_copy_heap.h"

Type* makePersonType() {
    Type* t = makeType(
        "Person",
        {makeField("age", INT_32),
         makeSelfField("next")});
    return t;
}

void testMarkSweep() {
    Type* personType = makePersonType();
    constexpr size_t HEAP_SIZE = 1024 * 1024;
    MarkSweepHeap heap(HEAP_SIZE);

    auto alloc = [&heap,&personType]() -> Object* {
        Object* obj = heap.allocate(personType);
        if (obj == nullptr) {
            return nullptr;
        }
        GcValue age{(rand() % 100)};
        writeField(obj, 0, age);
        return obj;
    };

    MutatorManager manager(1, alloc, heap.getReadBarrier(), heap.getWriteBarrier());
    manager.start();

    int gcCount = 0;
    for (int i = 0; i < 5; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        heap.collect(manager);
        ++gcCount;
        std::cout << "[Main] GC #" << gcCount << " completed. "
                  << "Heap used=" << heap.usedBytes() << "/" << heap.totalBytes()
                  << ", objects=" << heap.objectCount() << std::endl;
    }

    std::cout << "\n=== Final Heap State ===" << std::endl;
    std::cout << "Total GC cycles: " << gcCount << std::endl;
    std::cout << "Objects alive: " << heap.objectCount() << std::endl;
    std::cout << "Bytes used: " << heap.usedBytes() << " / " << heap.totalBytes() << std::endl;
}

void testConcurrentMarkSweep() {
    Type* personType = makePersonType();
    constexpr size_t HEAP_SIZE = 1024 * 1024 * 50;
    ConcurrentMarkSweepHeap heap(HEAP_SIZE);

    auto alloc = [&heap,&personType]() -> Object* {
        Object* obj = heap.allocate(personType);
        if (obj == nullptr) {
            return nullptr;
        }
        GcValue age{(rand() % 100)};
        writeField(obj, 0, age);
        return obj;
    };

    MutatorManager manager(20, alloc, heap.getReadBarrier(), heap.getWriteBarrier());
    manager.start();

    int gcCount = 0;
    for (int i = 0; i < 25; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        heap.collect(manager);
        ++gcCount;
        std::cout << "[Main] GC #" << gcCount << " completed. "
                  << "Heap used=" << heap.usedBytes() << "/" << heap.totalBytes()
                  << ", objects=" << heap.objectCount() << std::endl;
    }

    manager.stopAll();

    std::cout << "\n=== Final Heap State ===" << std::endl;
    std::cout << "Total GC cycles: " << gcCount << std::endl;
    std::cout << "Objects alive: " << heap.objectCount() << std::endl;
    std::cout << "Bytes used: " << heap.usedBytes() << " / " << heap.totalBytes() << std::endl;
}
void testObjectCreate() {
    Type* personType = makePersonType();
    constexpr size_t HEAP_SIZE = 1024 * 1024;
    MarkSweepHeap heap(HEAP_SIZE);
    const auto obj1 = heap.allocate(personType);
    const auto obj2 = heap.allocate(personType);
    writeField(obj1,0,GcValue(32));
    writeField(obj2,0,GcValue(34));
    const auto ref = pickRandomField(obj1);
    *ref = obj2;
    obj1->print();
}
std::atomic<int> counter{0};

void worker() {
    for (int i = 0; i < 100000; ++i) {
        int old;
        do {
            old = counter.load(std::memory_order_relaxed);
        } while (!counter.compare_exchange_weak(
            old, old + 1,
            std::memory_order_relaxed));
    }
}

void testConcurrentMarkCopy() {
    Type* personType = makePersonType();
    constexpr size_t HEAP_SIZE = 1024 * 1024;
    ConcurrentMarkCopyHeap heap(HEAP_SIZE);

    auto alloc = [&heap,&personType]() -> Object* {
        Object* obj = heap.allocate(personType);
        if (obj == nullptr) {
            return nullptr;
        }
        GcValue age{(rand() % 100)};
        writeField(obj, 0, age);
        return obj;
    };

    MutatorManager manager(10, alloc, heap.getReadBarrier(), heap.getWriteBarrier());
    manager.start();

    int gcCount = 0;
    for (int i = 0; i < 20; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        heap.collect(manager);
        ++gcCount;
        std::cout << "[Main] GC #" << gcCount << " completed. "
                  << "Heap used=" << heap.usedBytes() << "/" << heap.totalBytes()
                  << ", objects=" << heap.objectCount() << std::endl;
    }

    manager.stopAll();

    std::cout << "\n=== Final Heap State ===" << std::endl;
    std::cout << "Total GC cycles: " << gcCount << std::endl;
    std::cout << "Objects alive: " << heap.objectCount() << std::endl;
    std::cout << "Bytes used: " << heap.usedBytes() << " / " << heap.totalBytes() << std::endl;
}


void testConcurrentCompact() {
    Type* personType = makePersonType();
    constexpr size_t HEAP_SIZE = 1024 * 1024 * 50;
    ConcurrentMarkCompactHeap heap(HEAP_SIZE);

    auto alloc = [&heap,&personType]() -> Object* {
        Object* obj = heap.allocate(personType);
        if (obj == nullptr) {
            return nullptr;
        }
        return obj;
    };

    MutatorManager manager(10, alloc, heap.getReadBarrier(), heap.getWriteBarrier());
    manager.start();

    int gcCount = 0;
    for (int i = 0; i < 100; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(1500));
        heap.collect(manager);
        ++gcCount;
        std::cout << "[Main] GC #" << gcCount << " completed. "
                  << "Heap used=" << heap.usedBytes() << "/" << heap.totalBytes()
                  << ", objects=" << heap.objectCount() << std::endl;
    }

    manager.stopAll();

    std::cout << "\n=== Final Heap State ===" << std::endl;
    std::cout << "Total GC cycles: " << gcCount << std::endl;
    std::cout << "Objects alive: " << heap.objectCount() << std::endl;
    std::cout << "Bytes used: " << heap.usedBytes() << " / " << heap.totalBytes() << std::endl;
}

int main() {
    testConcurrentMarkSweep();

}
