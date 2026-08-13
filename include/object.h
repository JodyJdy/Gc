
#ifndef GC_OBJECT_H
#define GC_OBJECT_H

#include "type.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iostream>
#include <ostream>

#include "object.h"

#define  OBJECT_ALIGNMENT  POINTER_SIZE

// 将 _size 对齐
#define  SIZE_ALIGN(size)   (((size) + OBJECT_ALIGNMENT - 1) / OBJECT_ALIGNMENT) * OBJECT_ALIGNMENT
// 计算地址对齐需要填充的尺寸
#define ADDR_PADDING(addr)  (OBJECT_ALIGNMENT - ((addr) % OBJECT_ALIGNMENT)) % OBJECT_ALIGNMENT

class  Object;

struct GcValue {
    uint8_t type;
    union {
        bool b;
        char c;
        int8_t i8;
        int16_t i16;
        int32_t i32;
        int64_t i64;
        void* obj;
    }value;
    GcValue(){}

    explicit GcValue(const bool b){
        value.b = b;
        type = BOOL;
    }

    explicit GcValue(const char c){
        value.c = c;
        type = CHAR;
    }

    explicit GcValue(const int8_t i8){
        value.i8 = i8;
        type = INT_8;
    }

    explicit GcValue(const int16_t i16){
        value.i16 = i16;
        type = INT_16;
    }

    explicit GcValue(const int32_t i32){
        value.i32 = i32;
        type = INT_32;
    }

    explicit GcValue(const int64_t i64){
        value.i64 = i64;
        type = INT_64;
    }

    explicit GcValue(void* obj){
        value.obj = obj;
        type = OBJECT;
    }
    explicit GcValue(Object* obj) {
        value.obj = obj;
        type = OBJECT;
    }
};

enum class ObjectColor : uint8_t {
    WHITE,
    GRAY,
    BLACK,
};

class alignas(OBJECT_ALIGNMENT) Object {
public:
    BaseType* type = nullptr;
    Object* forwarding = nullptr;
    uint8_t age = 0;
    ObjectColor color = ObjectColor::WHITE;

    Object() = default;

    explicit Object(BaseType* type) : type(type) {
    }

    void print() const;
};

inline std::ostream& operator<<(std::ostream & lhs, const ObjectColor rhs) {
    switch (rhs) {
       case ObjectColor::WHITE:
            return lhs << "WHITE";
            case ObjectColor::GRAY:
            return lhs << "GRAY";
            case ObjectColor::BLACK:
            return lhs << "BLACK";
    }
    return lhs << "UNKNOWN";
}

inline constexpr auto NULL_POINTER = nullptr;

[[nodiscard]] inline size_t objectSize(const BaseType* type) {
    const size_t size = sizeof(Object) +
                        (type != nullptr ? type->space() : 0);
    return SIZE_ALIGN(size);
}

[[nodiscard]] char* objectData(Object* object);
[[nodiscard]] const char* objectData(const Object* object);
Object* initializeObject(void* memory, BaseType* type);
Object** fieldAddress(Object* obj,size_t index);
//写入一个指针对象，例如 obj->field = val, array[i] = val
void writePointer(Object** ref,Object *val);
void writeField(Object* obj, size_t index, GcValue gc);
[[nodiscard]] GcValue readField(Object* obj, size_t index);
void writeItem(Object* obj, size_t index, GcValue gc);
Object** itemAddress(Object* array,size_t index);
[[nodiscard]] GcValue readItem(Object* obj, size_t index);

void walkObjectField(bool recursive,Object * obj,std::function<bool(Object*)> match,  std::function<void(Object* obj,size_t,Object* field,bool objField)> fieldVisitor);


inline void markBlack(Object* obj) {
    obj->color = ObjectColor::BLACK;
}
inline void markWhite(Object* obj) {
    obj->color = ObjectColor::WHITE;
}
inline void markGray(Object* obj) {
    obj->color = ObjectColor::GRAY;
}
inline bool isBlack(const Object* obj) {
    return obj->color == ObjectColor::BLACK;
}
inline bool isWhite(const Object* obj) {
   return obj->color == ObjectColor::WHITE;
}
inline bool isGray(const Object* obj) {
    return obj->color == ObjectColor::GRAY;
}


#endif //GC_OBJECT_H
