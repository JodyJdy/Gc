#include "../include/heap.h"
#include "../include/object.h"


void recursiveMarkObject(Object* obj,ObjectColor color){
    //如果颜色匹配直接结束，防止递归无法结束
    if (obj == nullptr || obj->color == color) {
        return;
    }
    obj->color = color;
    BaseType* type = obj->type;
    if (type == nullptr) {
        return;
    }
    if (const auto* t = dynamic_cast<Type*>(type)) {
        for (size_t i = 0; i < t->fields.size(); ++i) {
            if (const Field* f = t->fields[i]; f == nullptr || f->storageType != POINTER) {
                continue;
            }
            if (const GcValue v = read_field(obj, i); v.type == OBJECT) {
                recursiveMarkObject(static_cast<Object*>(v.value.obj),color);
            }
        }
    } else if (const auto* a = dynamic_cast<ArrayType*>(type)) {
        if (a->elementStorageType == POINTER) {
            for (uint32_t i = 0; i < a->length; ++i) {
                if (const GcValue v = read_item(obj, i); v.type == OBJECT) {
                    recursiveMarkObject(static_cast<Object*>(v.value.obj),color);
                }
            }
        }
    }
}


