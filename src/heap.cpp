#include "../include/heap.h"
#include "../include/object.h"


void recursiveMarkObject(Object* obj,ObjectColor color){
    auto match = [&](Object* o) {
        //如果颜色匹配直接结束，防止递归无法结束
        if (o != nullptr && o->color != color) {
            o->color = color;
            return true;
        }
        return false;
    };
    //标记对象的工作已经在match 中完成
    auto visitor =  [](Object*,size_t,Object*,bool){};
    walkObjectField(true,obj,match,visitor);
}


