#include <iostream>
#include <thread>
#include <chrono>
#include <vector>

#include "mark_compact_heap.h"
#include "mark_copy_heap.h"
#include "ref_count_heap.h"
#include "mark_sweep_heap.h"

Type* makePersonType() {
    Type* t = makeType(
        "Person",
        {makeField("age", INT_32),
         makeSelfField("next")});
    return t;
}

void testHeap(Heap& heap, const uint8_t mutNum, const uint8_t gcRound, const uint16_t gcWait) {
    Type* personType = makePersonType();
    auto alloc = [&heap,&personType]() -> Object* {
        Object* obj = heap.allocate(personType);
        if (obj == nullptr) {
            return nullptr;
        }
        return obj;
    };

    MutatorManager manager(mutNum, alloc, heap.getReadBarrier(), heap.getWriteBarrier());
    manager.start();

    int gcCount = 0;
    for (int i = 0; i < gcRound; ++i) {
        std::this_thread::sleep_for(std::chrono::milliseconds(gcWait));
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

void testMarkSweep() {
    constexpr size_t HEAP_SIZE = 1024 * 1024;
    MarkSweepHeap heap(HEAP_SIZE);
    testHeap(heap,1,5,1500);
}

void testConcurrentMarkSweep() {
    constexpr size_t HEAP_SIZE = 1024 * 1024 * 50;
    ConcurrentMarkSweepHeap heap(HEAP_SIZE);
    testHeap(heap,10,20,500);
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

void testConcurrentMarkCopy() {
    constexpr size_t HEAP_SIZE = 1024 * 1024;
    ConcurrentMarkCopyHeap heap(HEAP_SIZE);
    testHeap(heap,10,20,500);
}

void testConcurrentCompact() {
    constexpr size_t HEAP_SIZE = 1024 * 1024 * 50;
    ConcurrentMarkCompactHeap heap(HEAP_SIZE);
    testHeap(heap,10,50,1500);
}
void  testConcurrentRefCount() {
    constexpr size_t HEAP_SIZE = 1024 * 1024 * 50;
    ConcurrentRefCountHeap heap(HEAP_SIZE);
    testHeap(heap,10,20,500);
 }

int main() {
    testConcurrentRefCount();
}
