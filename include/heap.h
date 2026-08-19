#ifndef GC_HEAP_H
#define GC_HEAP_H

#include<functional>
#include <stack>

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

    
    virtual  std::function<Object* (Object **)> getReadBarrier (){
        return [](Object **ref){
            return *ref;
        };
    }

    virtual std::function<void(Object* , Object **, Object *)> getWriteBarrier(){
        return [](Object*,Object **ref,Object* val){
            if(ref){
                *ref =val;
            }
        };
    }

    [[nodiscard]] virtual size_t usedBytes()  = 0;
    [[nodiscard]] virtual size_t totalBytes()  = 0;
    [[nodiscard]] virtual size_t objectCount()  = 0;

protected:
    Heap() = default;
};

std::function<void(Object* obj,size_t,Object* field,bool objField)> workAddFieldFunc(std::stack<Object*> &stack);
const std::function<void(Object*)> defaultPostProcess = [](Object*){};
const std::function<bool(Object*)> defaultPreProcess = [](Object*){return true;};

/**
 * 处理工作列表
 * @param workList
 * @param preprocess  前置处理
 * @param processField 处理对象的field
 * @param postProcess  field处理完后的后置处理
 */
void processWorkList(std::stack<Object*>& workList, const std::function<bool(Object*)> &preprocess, const std::function<void(Object* obj,size_t,Object* field,bool objField)> &processField, const std::function<void(Object*)> &postProcess = defaultPostProcess);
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
 * 处理所有stack中的Forwarding
 */
void fixStackForwarding(const MutatorManager& manager);

/**
 *初始化根节点，不设置颜色
 */
void initRoots(std::stack<Object*>& workList,const MutatorManager& manager);
/**
 *初始化根节点并设置颜色
 */
void initRootsColor(std::stack<Object*>& workList,const MutatorManager& manager,ObjectColor color);
#endif
