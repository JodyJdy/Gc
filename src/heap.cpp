#include "../include/heap.h"
#include "../include/object.h"
#include <functional>


void recursiveMarkObject(Object* obj,std::function<bool(Object*)> match){
    //标记对象的工作已经在match 中完成
    auto visitor =  [](Object*,size_t,Object*,bool){};
    walkObjectField(true,obj,match,visitor);
}



void fixObjectForwarding(Object* obj) {
    auto match = [](const Object*) {
        return true;
    };
    auto fieldVisitor = [](Object* src, const size_t index, const Object* field, const bool objField) {
        if (field && field->forwarding) {
            if (objField) {
                writeField(src,index,GcValue(field->forwarding));
            } else {
                writeItem(src,index,GcValue(field->forwarding));
            }
        }
    };
    walkObjectField(false,obj,match,fieldVisitor);
}

void fixStackForwarding(const MutatorManager& manager){
    for (auto& m : manager.mutators) {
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
