#ifndef GC_HEAP_H
#define GC_HEAP_H

#include "type.h"
#include "object.h"
#include "mutator.h"

class Heap {
public:
    virtual ~Heap() = default;

    Heap(const Heap&) = delete;
    Heap& operator=(const Heap&) = delete;

    virtual Object* allocate(BaseType* type) = 0;

    virtual void collect(MutatorManager& manager) = 0;


    virtual std::function<Object *(BaseType*)> getAlloc() {
        return [](BaseType*){
            return nullptr;
        };
    }
    
    virtual  std::function<void (Object **)> getReadBarrier (){
        return [](Object **ref){
        };
    }

    virtual std::function<void(Object* , Object **, Object *)> getWriteBarrier(){
        return [](Object*,Object **ref,Object* val){
            if(ref){
                *ref =val;
            }
        };
    }

    [[nodiscard]] virtual size_t usedBytes() const = 0;
    [[nodiscard]] virtual size_t totalBytes() const = 0;
    [[nodiscard]] virtual size_t objectCount() const = 0;

protected:
    Heap() = default;
};

void recursiveMarkObject(Object* obj,ObjectColor color);

template <typename Visitor>
void walkHeapRange(char* start,const char* end,Visitor visitor){ 
        char* cursor = start;
        while (cursor < end) {
            if (cursor >= end) {
                break;
            }
            if (auto* obj = reinterpret_cast<Object*>(cursor); obj->type != nullptr) {
                const size_t sz = objectSize(obj->type);
                visitor(obj);
                cursor += sz;
            } else {
                cursor += OBJECT_ALIGNMENT;
            }
        }
}


#endif
