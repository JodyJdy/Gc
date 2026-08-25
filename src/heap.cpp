#include "../include/heap.h"
#include "../include/object.h"
#include <functional>
#include <stack>


std::function<void(Object* obj,size_t,Object* field,bool objField)> workAddFieldFunc(std::stack<Object*> &stack) {
    return [&stack](Object*,size_t, Object* field,bool ) {
        if (field) {
            stack.push(field);
        }
    };
}

void processWorkList(std::stack<Object*>& workList, const std::function<bool(Object*)> &preprocess, const std::function<void(Object* obj,size_t,Object* field,bool objField)> &processField, const std::function<void(Object*)> &postProcess) {
    while (!workList.empty()) {
        Object* obj = workList.top();
        workList.pop();
        if (preprocess(obj)) {
            walkObjectField(false,obj,[](Object*){return true;},processField);
        }
        postProcess(obj);
    }
}



void fixObjectForwarding(Object* obj) {
    auto match = [](const Object*) {
        return true;
    };
    auto fieldVisitor = [](Object* src, const size_t index,  Object* field, const bool objField) {
        //这里一定要使用cas去修改，并发修正引用时，不会和Mutator冲突
        if (field && field->forwarding) {
            if (objField) {
                const auto addr = fieldAddress(src,index);
                casWritePointer(addr,field,field->forwarding);
            } else {
                const auto addr = itemAddress(src,index);
                casWritePointer(addr,field,field->forwarding);
            }
        }
    };
    walkObjectField(false,obj,match,fieldVisitor);
}

void fixStackForwarding(const MutatorManager& manager){
    for (auto& m : mutators) {
        for (Frame* f = m.frame; f != nullptr; f = f->prev) {
            for (Object*& obj : f->stack) {
                //含有转发地址，进行替换
                if(obj != nullptr && obj->forwarding){
                    obj = obj->forwarding;
                }
            }
        }
    }
}
void initRoots(std::stack<Object*>& workList,const MutatorManager& manager) {
    for (const auto& m : mutators) {
        for (const Frame* f = m.frame; f != nullptr; f = f->prev) {
            for (Object* obj : f->stack) {
                if (obj) {
                   workList.push(obj);
                }
            }
        }
    }
}

void initRootsColor(std::stack<Object*>& workList,const MutatorManager& manager, const ObjectColor color){
    for (const auto& m : mutators) {
        for (const Frame* f = m.frame; f != nullptr; f = f->prev) {
            for (Object* obj : f->stack) {
                if (obj) {
                    obj->color = color;
                    workList.push(clearMark(obj));
                }
            }
        }
    }
}
