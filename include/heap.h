#ifndef GC_HEAP_H
#define GC_HEAP_H

#include<functional>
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

void recursiveMarkObject(Object* obj,std::function<bool(Object*)> match);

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
/**
 * 处理Object Field中的所有Forwarding
 */
void fixObjectForwarding(Object* obj);
/**
 * 处理所有stack中的Forwading
 */
void fixStackForwarding(const MutatorManager& manager);
#endif
