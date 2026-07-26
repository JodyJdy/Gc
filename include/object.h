
#ifndef GC_OBJECT_H
#define GC_OBJECT_H

#include "type.h"

#include <cstddef>
#include <cstdint>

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
};

enum class ObjectColor : uint8_t {
    WHITE,
    GRAY,
    BLACK,
};

class alignas(std::max_align_t) Object {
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

constexpr size_t OBJECT_ALIGNMENT = alignof(std::max_align_t);
inline constexpr std::nullptr_t NULL_POINTER = nullptr;

[[nodiscard]] inline size_t objectSize(const BaseType* type) {
    const size_t size = sizeof(Object) +
                        (type != nullptr ? type->space() : 0);
    return ((size + OBJECT_ALIGNMENT - 1) / OBJECT_ALIGNMENT) *
           OBJECT_ALIGNMENT;
}

[[nodiscard]] char* objectData(Object* object);
[[nodiscard]] const char* objectData(const Object* object);
Object* initializeObject(void* memory, BaseType* type);

void write_field(Object* obj, size_t index, GcValue gc);
[[nodiscard]] GcValue read_field(Object* obj, size_t index);
void write_item(Object* obj, size_t index, GcValue gc);
[[nodiscard]] GcValue read_item(Object* obj, size_t index);

#endif //GC_OBJECT_H
