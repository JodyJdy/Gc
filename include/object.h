
#ifndef GC_OBJECT_H
#define GC_OBJECT_H

#include "type.h"

#include <cstddef>
#include <cstdint>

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

inline constexpr auto NULL_POINTER = nullptr;

[[nodiscard]] inline size_t objectSize(const BaseType* type) {
    const size_t size = sizeof(Object) +
                        (type != nullptr ? type->space() : 0);
    return SIZE_ALIGN(size);
}

[[nodiscard]] char* objectData(Object* object);
[[nodiscard]] const char* objectData(const Object* object);
Object* initializeObject(void* memory, BaseType* type);
Object** field_address(Object* obj,size_t index);
//写入一个指针对象，例如 obj->field = val, array[i] = val
void write_pointer(Object** ref,Object *val);
void write_field(Object* obj, size_t index, GcValue gc);
[[nodiscard]] GcValue read_field(Object* obj, size_t index);
void write_item(Object* obj, size_t index, GcValue gc);
Object** item_address(Object* array,size_t index);
[[nodiscard]] GcValue read_item(Object* obj, size_t index);

#endif //GC_OBJECT_H
