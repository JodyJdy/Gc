
#include <functional>
#include <stack>
#include "heap.h"
#include "object.h"
#include "mutator.h"


FieldVisitor workAddFieldFunc(std::stack<Object*> &stack) {
    return [&stack](Object*,char*,BaseType*,size_t, Object* field,bool ) {
        if (field) {
            stack.push(field);
        }
    };
}

void processWorkList(std::stack<Object*>& workList, const std::function<bool(Object*)> &preprocess,FieldVisitor &processField, const std::function<void(Object*)> &postProcess) {
    while (!workList.empty()) {
        Object* obj = workList.top();
        workList.pop();
        if (preprocess(obj)) {
            walkObjectField(false,obj,objectData(obj),obj->type,processField);
        }
        postProcess(obj);
    }
}



void fixObjectForwarding(Object* obj) {
    auto fieldVisitor = [](Object* src, char* objData,BaseType* type,const size_t index,  Object* field, const bool objField) {
        //这里一定要使用cas去修改，并发修正引用时，不会和Mutator冲突
        if (field && field->forwarding) {
            if (objField) {
                const auto addr = fieldAddress(objData,dynamic_cast<Type *>(type),index);
                casWritePointer(addr,field,field->forwarding);
            } else {
                const auto addr = itemAddress(objData,dynamic_cast<ArrayType *>(type),index);
                casWritePointer(addr,field,field->forwarding);
            }
        }
    };
    walkObjectField(false,obj,objectData(obj),obj->type,fieldVisitor);
}

void fixStackForwarding(const MutatorManager& manager){
    for (auto& m : mutators) {
            for (Object*& obj : m.stack) {
                //含有转发地址，进行替换
                if(obj != nullptr && obj->forwarding){
                    obj = obj->forwarding;
                }
            }
    }
}
void initRoots(std::stack<Object *> &workList) {
    for (const auto& m : mutators) {
            for (Object* obj : m.stack) {
                if (obj) {
                   workList.push(obj);
                }
            }
        }
}

void initRootsColor(std::stack<Object *> &workList, const ObjectColor color){
    for (const auto& m : mutators) {
            for (Object* obj : m.stack) {
                if (obj) {
                    obj->color = color;
                    workList.push(clearMark(obj));
                }
            }
    }
}
