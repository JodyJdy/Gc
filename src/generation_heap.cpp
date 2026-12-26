#include <iostream>
#include "generation_heap.h"
#include "mutator.h"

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
    delete[] heap;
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

void GenerationalHeap::markYoung(const MutatorManager& manager){
    auto fieldVisitor = [this](Object*,char*,BaseType*, const size_t , Object * field,bool) {
        if(field == nullptr ||!isInYoungGen(field)){
            return;
        }
        markBlack(field);
    };

    //记忆集中的老年代对象作为额外根，标记年轻代对象,无需递归处理
    rememberedSet.forEach([&](Object* oldObj) {
        walkObjectField(false,oldObj,objectData(oldObj),oldObj->type,fieldVisitor);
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
            markWhite(obj);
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
                    obj->forwarding.load(std::memory_order_acquire)->color = ObjectColor::BLACK;
                }
            }
            obj->forwarding.load(std::memory_order_acquire)->forwarding = nullptr;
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

void GenerationalHeap::markPhase(const MutatorManager& manager){
    std::stack<Object*> workList;
    //初始化根节点
    initRoots(workList);
    auto process = [this](Object* o) {
        if (o == nullptr || !this->inHeap(o)) {
            return false;
        }
        //如果颜色匹配直接结束，防止无法结束
        if (o->color != ObjectColor::BLACK) {
            markBlack(o);
            return true;
        }
        return false;
    };
    processWorkList(workList,process,workAddFieldFunc(workList));
}

void GenerationalHeap::rebuildRememberSet(){
    auto fieldVisitor = [this](Object* src,char*,BaseType*, const size_t , const Object * field,bool) {
        //存在 老年代对象-> 新生代的引用
        if(field && this->isInYoungGen(field)){
            this->rememberedSet.add(src);
        }
    };
    oldGen->walkHeap([&fieldVisitor](Object* obj){
        walkObjectField(false,obj,objectData(obj),obj->type,fieldVisitor);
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
    if (youngCollectCount >= FULL_GC_INTERVAL) {
        fullCollect(manager);
    } else {
        youngCollect(manager);
    }
}

void GenerationalHeap::fixRememberSetReferences() {
    //修正记忆集中的引用，让老年代指向年轻对象的新地址
    auto fieldVisitor = [this](Object* src,char* objData,BaseType* type, const size_t index , const Object * field, const bool objField) {
        if (!isInYoungGen(field)) {
            return;
        }
        if (field->forwarding) {
            if (objField) {
                writeField(objData,dynamic_cast<Type *>(type),index,GcValue(field->forwarding));
            } else {
                writeItem(objData,dynamic_cast<ArrayType*>(type),index,GcValue(field->forwarding));
            }
        }
    };
    //老年代指向的年轻代被晋升到了老年代中，需要修正相关引用
    rememberedSet.forEach([&](Object* oldObj) {
        walkObjectField(false,oldObj,objectData(oldObj),oldObj->type,fieldVisitor);
    });
}

size_t GenerationalHeap::usedBytes()  {
    return youngGen->usedBytes() + oldGen->usedBytes();
}

size_t GenerationalHeap::totalBytes()  {
    return youngGen->totalBytes() + oldGen->totalBytes();
}

size_t GenerationalHeap::objectCount()  {
    return youngGen->objectCount() + oldGen->objectCount();
}
