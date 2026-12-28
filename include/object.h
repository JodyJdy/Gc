
#ifndef GC_OBJECT_H
#define GC_OBJECT_H

#include <atomic>

#include "type.h"

#include <functional>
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
    explicit GcValue(decltype(nullptr)) {
        value.obj = nullptr;
        type = OBJECT;
    }
};

enum class ObjectColor : uint8_t {
    WHITE = 100,
    GRAY,
    BLACK,
};

class alignas(OBJECT_ALIGNMENT) Object {
public:
    BaseType* type = nullptr;
    std::atomic<Object*> forwarding = std::atomic<Object*>(nullptr);
    std::atomic<uint32_t> refCount = 0;
    uint8_t age = 0;
    ObjectColor color = ObjectColor::WHITE;

    Object() = default;

    explicit Object(BaseType* type) : type(type) {
    }

    void print();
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

struct FieldLocation {
    Field* field;
    char* address;
};

FieldLocation locateField(char* objData, const Type* type, size_t index);
FieldLocation locateField(Object* object, size_t index);
Object* initializeObject(void* memory, BaseType* type);

Object** fieldAddress(char* objData,  Type* type,size_t index);
Object** fieldAddress(Object* obj,size_t index);
//写入一个指针对象，例如 obj->field = val, array[i] = val
void writePointer(Object** ref,Object *val);
void writeField(Object* obj, size_t index, GcValue gc);
void writeField(char* objData,  Type* type, size_t index, GcValue gc);

inline bool casWritePointer(Object** ref, Object* expect, Object* newVal) {
    return __atomic_compare_exchange_n(
        ref,
        &expect,
        newVal,
        false,
        __ATOMIC_ACQ_REL,
        __ATOMIC_ACQUIRE
    );
}
GcValue readField(char* objData, const Type* type, const size_t index);
[[nodiscard]] GcValue readField(Object* obj, size_t index);

void writeItem(char* objData, const ArrayType* type, size_t index, GcValue gc);
void writeItem(Object* obj, size_t index, GcValue gc);

Object** itemAddress(char* arrayData,ArrayType* type,size_t index);
Object** itemAddress(Object* array,size_t index);
[[nodiscard]] GcValue readItem(Object* obj, size_t index);
[[nodiscard]] GcValue readItem(char* objData, const ArrayType* type, size_t index);
// objData 可能是 src的 对象数据，也可能是src 某一个 value object field的数据，type 表示objData对应的类型
using FieldVisitor =const  std::function<void(Object* src,char* objData,BaseType* type,size_t,Object* field,bool objField)>;

void walkObjectField(bool recursive,Object* src, char * curObjData,BaseType* type, FieldVisitor &fieldVisitor);

void walkObjectField(bool recursive,Object* src, FieldVisitor &fieldVisitor);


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




inline Object**  getForwardingFieldRef(Object* obj, Object** ref) {
    const char* objAddr = reinterpret_cast<char*>(obj);
    const char* fieldAddr = reinterpret_cast<char*>(ref);
    const auto forwardAddr = reinterpret_cast<char*>(obj->forwarding.load(std::memory_order_acquire));
    return reinterpret_cast<Object **> (fieldAddr - objAddr + forwardAddr);
}
inline Object** getMovedFieldRef(Object* obj,Object* moved, Object** ref) {
    const char* objAddr = reinterpret_cast<char*>(obj);
    const char* fieldAddr = reinterpret_cast<char*>(ref);
    const auto movAddr = reinterpret_cast<char*>(moved);
    return reinterpret_cast<Object **> (fieldAddr - objAddr + movAddr);
}

/**
 *等待对象的forwarding字段不是 forwarding参数
 */
void waitObjForwardNotIs(const Object *obj,const Object* forwarding);

/**
 *等待对象的forwarding字段是forwarding参数
 */
void waitObjForwardIs(const Object *obj,const Object* forwarding);

/**
 * 用于清除指针标记
 */
constexpr uintptr_t CLEAR_MARK = ~0B11;

inline  Object* clearMark(Object* obj) {
    if (!obj) {
        return nullptr;
    }
    return reinterpret_cast<Object *>(reinterpret_cast<uintptr_t>(obj) & CLEAR_MARK);
}

#endif //GC_OBJECT_H
