#include "../include/generation_heap.h"

GenerationalHeap::GenerationalHeap(const size_t youngSize, const size_t oldSize) {
    //分别创建新生代和老年代的堆
    youngGen = new MarkCopyHeap(youngSize);
    oldGen = new MarkCompactHeap(oldSize);
}

GenerationalHeap::~GenerationalHeap() {
    delete youngGen;
    delete oldGen;
}

bool GenerationalHeap::isInYoungGen(const void* ptr) const {
    return youngGen->isInHeap(ptr);
}

bool GenerationalHeap::isInOldGen(const void* ptr) const {
    return oldGen->isInHeap(ptr);
}

Object* GenerationalHeap::allocate(BaseType* type) {
    // 所有新对象都分配到年轻代
    Object* obj = youngGen->allocate(type);
    if (obj) {
        obj->age = 0; // 新对象年龄为0
    }
    return obj;
}

// 写屏障：检测跨代引用
void generationalWriteBarrier(Object* src, Object** ref, Object* val) {
    // 实际写入
    if (ref) {
        *ref = val;
    }
}

std::function<void(Object*, Object**, Object*)> GenerationalHeap::getWriteBarrier() {
    return [this](Object* src, Object** ref, Object* val) {
        // 执行写入
        if (ref) {
            *ref = val;
        }
        //如果存在 老年代 -> 新生代的引用， 更新记忆集
        if (src != nullptr && val != nullptr && isInOldGen(src) && isInYoungGen(val)) {
            rememberedSet.add(src);
        }
    };
}

void GenerationalHeap::youngCollect(MutatorManager& manager) {
    std::cout << "[GC Generational] Minor GC start..." << std::endl;
    manager.stopTheWorld();

    //晋升年轻代的对象
    promoteTenuredObjects(manager);

    auto match = [](const Object*) {return true;};

    auto fieldVisitor = [this](Object*, const size_t , Object * field,bool) {
        if (!isInYoungGen(field)) {
           return;
        }
        recursiveMarkObject(field, ObjectColor::BLACK);
    };

    //进行对象的标记,记忆集中的老年代对象作为额外根，标记年轻代对象
    rememberedSet.forEach([&](Object* oldObj) {
        walkObjectField(false,oldObj,match,fieldVisitor);
    });
    youngGen->markPhase(manager);
    youngGen->copyPhase();
    youngGen->collect(manager);
    youngGen->fixHeapReferences(manager);
    //修正记忆集中的引用
    fixRememberSetReferences();
    //全部处理完成后，切换堆
    youngGen->switchHeap();
    //重建记忆集合 todo
    youngCollectCount++;
    std::cout << "[GC Generational] Minor GC done." << std::endl;

    manager.resumeAll();
}

// Full GC: 回收两代
void GenerationalHeap::fullCollect(MutatorManager& manager) {
    std::cout << "[GC Generational] Full GC start..." << std::endl;

    manager.stopTheWorld();

    // 先回收年轻代（晋升存活对象到老年代）
    // 再回收老年代
    youngGen->collect(manager);
    oldGen->collect(manager);

    //todo 重建记忆集合
    rememberedSet.clear();
    youngCollectCount = 0;

    std::cout << "[GC Generational] Full GC done." << std::endl;
    manager.resumeAll();
}

void GenerationalHeap::collect(MutatorManager& manager) {
    // 每 N 次 Minor GC 后触发一次 Full GC
    if (youngCollectCount >= FULL_GC_INTERVAL) {
        fullCollect(manager);
    } else {
        youngCollect(manager);
    }
}

static void fixStack(const MutatorManager& manager){
    for (auto& m : manager.mutators) {
        for (Frame* f = m.frame; f != nullptr; f = f->prev) {
            for (Object*& obj : f->stack) {
                if(obj != nullptr && obj->forwarding){
                    obj = obj->forwarding;
                }
            }
        }
    }
}
void GenerationalHeap::fixRememberSetReferences() {
    //修正记忆集中的引用
    auto match = [](const Object*) {return true;};
    auto fieldVisitor = [this](Object* obj, const size_t index , Object * field,bool objField) {
        if (!isInYoungGen(field)) {
            return;
        }
        if (field->forwarding) {
            if (objField) {
                writeField(obj,index,GcValue(field->forwarding));
            } else {
                writeItem(obj,index,GcValue(field->forwarding));
            }
        }
    };
    //老年代指向的年轻代被晋升到了老年代中，需要修正相关引用
    rememberedSet.forEach([&](Object* oldObj) {
        walkObjectField(false,oldObj,match,fieldVisitor);
    });
}
// 晋升：将年轻代中年龄达标的对象复制到老年代
void GenerationalHeap::promoteTenuredObjects(MutatorManager& manager) {
    //拷贝年轻代对象到老年代
    youngGen->walkHeap(youngGen->heapStart,[&](Object* obj) {
        if (obj || obj->age < TENURE_THRESHOLD) {
            return;
        }
        //将年轻代的对象拷贝到老年代
        const size_t size = objectSize(obj->type);
        obj->color = ObjectColor::WHITE;
        obj->forwarding = oldGen->allocate(obj->type);
        memcpy(obj->forwarding,obj,size);
        obj->forwarding->forwarding = nullptr;
    });
    //修正栈中和记忆集中的引用
    fixStack(manager);
    //修正记忆集中的引用
    fixRememberSetReferences();
}

size_t GenerationalHeap::usedBytes() const {
    return youngGen->usedBytes() + oldGen->usedBytes();
}

size_t GenerationalHeap::totalBytes() const {
    return youngGen->totalBytes() + oldGen->totalBytes();
}

size_t GenerationalHeap::objectCount() const {
    return youngGen->objectCount() + oldGen->objectCount();
}
