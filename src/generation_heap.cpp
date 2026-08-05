#include "../include/generation_heap.h"

GenerationalHeap::GenerationalHeap(const size_t youngSize, const size_t oldSize) {
    //创建连续的堆，划分出新生代/老年代
    const size_t youngAlign = SIZE_ALIGN(youngSize);
    const size_t oldAlign = SIZE_ALIGN(oldSize);
    totalSize = youngAlign + oldAlign;
    heap = new char[totalSize];
    youngGen = new MarkCopyHeap(heap,youngAlign);
    oldGen = new MarkCompactHeap(heap + youngAlign,oldAlign);

}

GenerationalHeap::~GenerationalHeap() {
    delete youngGen;
    delete oldGen;
}

bool GenerationalHeap::inHeap(const void* ptr) const{
    return ptr >= heap && ptr < heap + totalSize;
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
        obj->age = 0; 
    }
    return obj;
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

void GenerationalHeap::markYoung(MutatorManager& manager){
    auto match = [](const Object*) {return true;};
    auto fieldVisitor = [this](Object*, const size_t , Object * field,bool) {
        if(field == nullptr ||!isInYoungGen(field)){
            return;
        }
        field->color = ObjectColor::BLACK;
    };

    //记忆集中的老年代对象作为额外根，标记年轻代对象,无需递归处理
    rememberedSet.forEach([&](Object* oldObj) {
        walkObjectField(false,oldObj,match,fieldVisitor);
    });
    youngGen->markPhase(manager);
}

void GenerationalHeap::copyYoung(bool setBlack){
    //记录下一个可用的地址
    size_t availablePos = 0;
    youngGen->walkHeap(youngGen->fromStart,[this,&availablePos,setBlack](Object* obj) {
        //将存活的对象复制到另一个区域
        if (obj->color == ObjectColor::BLACK) {
            const size_t size = objectSize(obj->type);
            obj->color = ObjectColor::WHITE;
            obj->age++;
            if(obj->age < TENURE_THRESHOLD){
                obj->forwarding = reinterpret_cast<Object *>(youngGen->toStart + availablePos);
                memcpy(obj->forwarding,obj,size);
                availablePos+= size;
            } else{
                //将年轻代的对象拷贝到老年代
                obj->forwarding = oldGen->allocate(obj->type);
                memcpy(obj->forwarding,obj,size);
                if(setBlack){
                    obj->forwarding->color = ObjectColor::BLACK;
                }
            }
            obj->forwarding->forwarding = nullptr;
        } 
    });

}

void GenerationalHeap::youngCollect(MutatorManager& manager) {
    std::cout << "[GC Generational] Minor GC start..." << std::endl;
    manager.stopTheWorld();
    markYoung(manager);
    copyYoung(false);
    youngGen->fixHeapReferences(manager);
    //修正记忆集中的引用
    fixRememberSetReferences();
    //全部处理完成后，切换堆
    youngGen->switchHeap();
    youngCollectCount++;
    std::cout << "[GC Generational] Minor GC done." << std::endl;
    manager.resumeAll();
}

void GenerationalHeap::markObject(Object* obj){
    auto match = [this](Object* o) {
        if (o == nullptr || !this->inHeap(o)) {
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

void GenerationalHeap::markPhase(const MutatorManager& manager){
    for (auto& m : manager.mutators) {
        for (const Frame* f = m.frame; f != nullptr; f = f->prev) {
            for (Object* obj : f->stack) {
                markObject(obj);
            }
        }
    }
}

void GenerationalHeap::rebuildRememberSet(){
    auto match = [](const Object*) {return true;};
    auto fieldVisitor = [this](Object* obj, const size_t , Object * field,bool) {
        //存在 老年代对象-> 新生代的引用
        if(field && this->isInYoungGen(field)){
            this->rememberedSet.add(obj);
        }
    };
    oldGen->walkHeap([this,&match,&fieldVisitor](Object* obj){
        walkObjectField(false,obj,match,fieldVisitor);
    });
}

void GenerationalHeap::fullCollect(MutatorManager& manager) {
    std::cout << "[GC Generational] Full GC start..." << std::endl;
    manager.stopTheWorld();
    //全堆遍历
    markPhase(manager);
    //处理minorGc
    copyYoung(true);
    youngGen->fixHeapReferences(manager);
    fixRememberSetReferences();
    //全部处理完成后，切换堆
    youngGen->switchHeap();
    oldGen->calForwardingAddress();
    oldGen->fixHeapReferences(manager);
    //移动对象
    oldGen->movingPhase();
    youngCollectCount = 0;
    rememberedSet.clear();
    rebuildRememberSet();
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

void GenerationalHeap::fixRememberSetReferences() {
    //修正记忆集中的引用，让老年代指向年轻对象的新地址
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

size_t GenerationalHeap::usedBytes() const {
    return youngGen->usedBytes() + oldGen->usedBytes();
}

size_t GenerationalHeap::totalBytes() const {
    return youngGen->totalBytes() + oldGen->totalBytes();
}

size_t GenerationalHeap::objectCount() const {
    return youngGen->objectCount() + oldGen->objectCount();
}
