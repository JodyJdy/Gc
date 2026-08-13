#ifndef GC_TYPE_H
#define GC_TYPE_H
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

//存储类型
#define  VALUE  0
#define   POINTER 1
#define POINTER_SIZE (sizeof(void *))

//字段类型
#define  BOOL  0
#define CHAR  1
#define INT_8  2
#define INT_16  3
#define INT_32  4
#define INT_64  5
#define OBJECT  6
#define TYPE_NUM  (OBJECT + 1)

#define  IS_OBJ(type)   (type) == OBJECT
//字段占用空间
constexpr  uint8_t SPACES[TYPE_NUM] ={
   1,1,1,2,4,POINTER_SIZE,0
};

/**
 * 字段类型
 **/
class BaseType {
public:
    std::string name;

    BaseType() = default;

    explicit BaseType(std::string name) : name(std::move(name)) {
    }

    virtual ~BaseType() = default;
    [[nodiscard]] virtual size_t space() const = 0;
};

// OBJECT 字段的 objectType 为该值时，表示字段引用所属 Type 自身。
inline const auto SELF_TYPE =
    reinterpret_cast<BaseType*>(static_cast<uintptr_t>(1));

class Field {
public:
    std::string name;
    uint8_t storageType = VALUE;
    uint8_t type = BOOL;
    BaseType* objectType = nullptr;

    Field() = default;

    Field(std::string name, const uint8_t type, const uint8_t storageType = VALUE,
          BaseType* objectType = nullptr)
        : name(std::move(name)), storageType(storageType), type(type),
          objectType(objectType) {
        if (type == OBJECT && objectType == SELF_TYPE &&
            storageType != POINTER) {
            throw std::invalid_argument(
                "A self-referential field must use POINTER storage");
        }
    }

    [[nodiscard]] size_t space() const;
};

class Type : public BaseType {
public:
    std::vector<Field*> fields;
    std::vector<size_t> fieldOffsets;
    size_t cachedSpace = 0;

    Type() = default;

    explicit Type(std::string name, std::vector<Field*> fields = {})
        : BaseType(std::move(name)), fields(std::move(fields)) {
        computeOffsets();
    }

    void computeOffsets();

    [[nodiscard]] size_t space() const override;
};

class ArrayType : public BaseType {
public:
    uint32_t length = 0;
    uint8_t elementType = BOOL;
    uint8_t elementStorageType = VALUE;
    BaseType* elementObjectType = nullptr;

    ArrayType() = default;

    ArrayType(std::string name, const uint32_t length, const uint8_t elementType,
              const uint8_t elementStorageType = VALUE,
              BaseType* elementObjectType = nullptr)
        : BaseType(std::move(name)), length(length), elementType(elementType),
          elementStorageType(elementStorageType),
          elementObjectType(elementObjectType) {
    }

    [[nodiscard]] size_t elementSize() const;

    [[nodiscard]] size_t space() const override;
};

Field* makeField(std::string name, uint8_t type,
                 uint8_t storageType = VALUE);
Field* makeObjectField(std::string name, BaseType* objectType,
                       uint8_t storageType = VALUE);
Field* makeSelfField(std::string name, uint8_t storageType = POINTER);
Type* makeType(std::string name, std::vector<Field*> fields = {});
ArrayType* makeArrayType(std::string name, uint32_t length,
                         uint8_t elementType,
                         uint8_t elementStorageType = VALUE,
                         BaseType* elementObjectType = nullptr);

#endif //GC_TYPE_H
