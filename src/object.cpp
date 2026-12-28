
#include <chrono>
#include <cstring>
#include <iostream>
#include <new>
#include <stdexcept>
#include <thread>
#include <unordered_set>

#include "object.h"


void writeNullPointer(char* address) {
    void* nullPointer = NULL_POINTER;
    std::memcpy(address, &nullPointer, POINTER_SIZE);
}

void initializeTypeData(char* data, const BaseType* type);

void initializeFieldData(char* data, const Field& field) {
    if (field.storageType == POINTER) {
        writeNullPointer(data);
    } else if (field.type == OBJECT) {
        initializeTypeData(data, field.objectType);
    } else if (field.type < TYPE_NUM) {
        std::memset(data, 0, SPACES[field.type]);
    }
}

void initializeArrayData(char* data, const ArrayType& arrayType) {
    const size_t elementSize = arrayType.elementSize();

    for (uint32_t index = 0; index < arrayType.length; ++index) {
        char* element = data + index * elementSize;
        if (arrayType.elementStorageType == POINTER) {
            writeNullPointer(element);
        } else if (arrayType.elementType == OBJECT) {
            initializeTypeData(element, arrayType.elementObjectType);
        } else if (arrayType.elementType < TYPE_NUM) {
            std::memset(element, 0, SPACES[arrayType.elementType]);
        }
    }
}

void initializeTypeData(char* data, const BaseType* type) {
    if (type == nullptr || type == SELF_TYPE) {
        return;
    }

    if (const auto* objectType = dynamic_cast<const Type*>(type)) {
        for (size_t i = 0; i < objectType->fields.size(); ++i) {
            if (const Field* field = objectType->fields[i]; field != nullptr) {
                initializeFieldData(data + objectType->fieldOffsets[i], *field);
            }
        }
    } else if (const auto* arrayType = dynamic_cast<const ArrayType*>(type)) {
        initializeArrayData(data, *arrayType);
    }
}


char* objectData(Object* object) {
    return object != nullptr ? reinterpret_cast<char*>(object) + sizeof(Object)
                             : nullptr;
}

const char* objectData(const Object* object) {
    return object != nullptr
               ? reinterpret_cast<const char*>(object) + sizeof(Object)
               : nullptr;
}

Object* initializeObject(void* memory, BaseType* type) {
    if (memory == nullptr) {
        return nullptr;
    }
    auto* object = new (memory) Object(type);
    initializeTypeData(objectData(object), type);
    return object;
}


FieldLocation locateField(char* objData, const Type* type, const size_t index) {
    if (type == nullptr || index >= type->fields.size() ||
            type->fields[index] == nullptr) {
        throw std::out_of_range("Invalid object field index");
            }
    return {type->fields[index], objData + type->fieldOffsets[index]};
}


FieldLocation locateField(Object* object, const size_t index) {
    const auto* objectType = object != nullptr
                                 ? dynamic_cast<const Type*>(object->type)
                                 : nullptr;
    if (objectType == nullptr || index >= objectType->fields.size() ||
        objectType->fields[index] == nullptr) {
        throw std::out_of_range("Invalid object field index");
    }

    return {objectType->fields[index], objectData(object) + objectType->fieldOffsets[index]};
}

struct ItemLocation {
    const ArrayType* arrayType;
    char* address;
};

char* locateItem(char* objData, const ArrayType* type, const size_t index) {
    if (type == nullptr || index >= type->length) {
        throw std::out_of_range("Invalid array item index");
    }
    return objData + index * type->elementSize();
}

ItemLocation locateItem(Object* object, const size_t index) {
    const auto* arrayType = object != nullptr
                                ? dynamic_cast<const ArrayType*>(object->type)
                                : nullptr;
    if (arrayType == nullptr || index >= arrayType->length) {
        throw std::out_of_range("Invalid array item index");
    }
    return {arrayType, objectData(object) + index * arrayType->elementSize()};
}

void checkValueType(const GcValue& value, const uint8_t expectedType) {
    if (value.type != expectedType) {
        throw std::invalid_argument("GcValue type does not match target type");
    }
}

void writeValue(char* address, const uint8_t type, const uint8_t storageType,
                const BaseType* objectType, const GcValue& value) {
    checkValueType(value, type);
    if (storageType == POINTER) {
        std::memcpy(address, &value.value.obj, POINTER_SIZE);
        return;
    }

    switch (type) {
        case BOOL:
            std::memcpy(address, &value.value.b, SPACES[BOOL]);
            break;
        case CHAR:
            std::memcpy(address, &value.value.c, SPACES[CHAR]);
            break;
        case INT_8:
            std::memcpy(address, &value.value.i8, SPACES[INT_8]);
            break;
        case INT_16:
            std::memcpy(address, &value.value.i16, SPACES[INT_16]);
            break;
        case INT_32:
            std::memcpy(address, &value.value.i32, SPACES[INT_32]);
            break;
        case INT_64:
            std::memcpy(address, &value.value.i64, SPACES[INT_64]);
            break;
        case OBJECT:
            if (value.value.obj == nullptr || objectType == nullptr ||
                objectType == SELF_TYPE) {
                throw std::invalid_argument("Invalid value object field");
            }
            std::memcpy(address, value.value.obj, objectType->space());
            break;
        default:
            throw std::invalid_argument("Unknown GcValue type");
    }
}

GcValue readValue(const char* address, uint8_t type, uint8_t storageType) {
    GcValue value{};
    value.type = type;
    // 指针对象， 将 address处记录的值 存储到 obj中, obj此时是一个指向 Object*  的指针!!!!
    if (storageType == POINTER) {
        std::memcpy(&value.value.obj, address, POINTER_SIZE);
        return value;
    }

    switch (type) {
        case BOOL:
            std::memcpy(&value.value.b, address, SPACES[BOOL]);
            break;
        case CHAR:
            std::memcpy(&value.value.c, address, SPACES[CHAR]);
            break;
        case INT_8:
            std::memcpy(&value.value.i8, address, SPACES[INT_8]);
            break;
        case INT_16:
            std::memcpy(&value.value.i16, address, SPACES[INT_16]);
            break;
        case INT_32:
            std::memcpy(&value.value.i32, address, SPACES[INT_32]);
            break;
        case INT_64:
            std::memcpy(&value.value.i64, address, SPACES[INT_64]);
            break;
        case OBJECT:
            // value object， 将 obj设置为 address, obj的值 实际存储的是value object 数据起始的地址!!!!
            //并不是对象指针！！！
            value.value.obj = const_cast<char*>(address);
            break;
        default:
            throw std::invalid_argument("Unknown field type");
    }
    return value;
}

void printTypeData(const BaseType* type, const char* data, std::ostream& output,
                   std::unordered_set<const Object*>& visited);

void printObject(Object* object, std::ostream& output,
                 std::unordered_set<const Object*>& visited) {
    if (!visited.insert(object).second) {
        output << "<cycle:" << object << ">";
        return;
    }
    printTypeData(object->type, objectData(object), output, visited);
    visited.erase(object);
}

void printValue(const uint8_t type, const uint8_t storageType, const BaseType* objectType,
                const char* data, std::ostream& output,
                std::unordered_set<const Object*>& visited) {
    const GcValue value = readValue(data, type, storageType);
    if (storageType == POINTER) {
        if (type == OBJECT) {
            if (value.value.obj == nullptr) {
               output << "null";
            } else {
                printObject(static_cast<Object*>(value.value.obj), output, visited);
            }
        } else {
            output << value.value.obj;
        }
        return;
    }

    switch (type) {
        case BOOL:
            output << (value.value.b ? "true" : "false");
            break;
        case CHAR:
            output << '\'' << value.value.c << '\'';
            break;
        case INT_8:
            output << static_cast<int>(value.value.i8);
            break;
        case INT_16:
            output << value.value.i16;
            break;
        case INT_32:
            output << value.value.i32;
            break;
        case INT_64:
            output << value.value.i64;
            break;
        case OBJECT:
            printTypeData(objectType, data, output, visited);
            break;
        default:
            output << "<unknown>";
            break;
    }
}

void printTypeData(const BaseType* type, const char* data, std::ostream& output,
                   std::unordered_set<const Object*>& visited) {
    if (type == nullptr || type == SELF_TYPE) {
        output << "<unknown>";
        return;
    }

    if (const auto* objectType = dynamic_cast<const Type*>(type)) {
        output << objectType->name << '{';
        bool first = true;
        for (size_t i = 0; i < objectType->fields.size(); ++i) {
            const Field* field = objectType->fields[i];
            if (field == nullptr) {
                continue;
            }
            if (!first) {
                output << ", ";
            }
            output << field->name << ':';
            printValue(field->type, field->storageType, field->objectType,
                       data + objectType->fieldOffsets[i], output, visited);
            first = false;
        }
        output << '}';
    } else if (const auto* arrayType = dynamic_cast<const ArrayType*>(type)) {
        output << arrayType->name << '[';
        const size_t itemSpace = arrayType->elementSize();
        for (uint32_t index = 0; index < arrayType->length; ++index) {
            if (index != 0) {
                output << ", ";
            }
            printValue(arrayType->elementType, arrayType->elementStorageType,
                       arrayType->elementObjectType, data + index * itemSpace,
                       output, visited);
        }
        output << ']';
    } else {
        output << "<unknown>";
    }
}

void writeField(char* objData,  Type* type,  size_t index, const GcValue gc) {
    const auto [field, address] = locateField(objData,type, index);
    writeValue(address, field->type, field->storageType,
               field->objectType, gc);
}

void writeField(Object* obj, const size_t index, const GcValue gc) {
    const auto [field, address] = locateField(obj, index);
    writeValue(address, field->type, field->storageType,
               field->objectType, gc);
}


Object** fieldAddress(char* objData,  Type* type, const size_t index) {
    const auto [_, address] = locateField(objData,type, index);
    return reinterpret_cast<Object **>(address);
}

Object** fieldAddress(Object* obj, const size_t index) {
    const auto [_, address] = locateField(obj, index);
    return reinterpret_cast<Object **>(address);
}

void writePointer(Object** ref,Object *val){
    *ref = val;
}


GcValue readField(char* objData, const Type* type, const size_t index) {
    const auto [field, address] = locateField(objData,type, index);
    return readValue(address, field->type,
                     field->storageType);
}

GcValue readField(Object* obj, const size_t index) {
    const auto [field, address] = locateField(obj, index);
    return readValue(address, field->type,
                     field->storageType);
}

void writeItem(char* objData, const ArrayType* type, const size_t index, const GcValue gc) {
    const auto  address = locateItem(objData,type, index);
    writeValue(address, type->elementType,
               type->elementStorageType,
               type->elementObjectType, gc);
}
void writeItem(Object* obj, const size_t index, const GcValue gc) {
    const auto [arrayType, address] = locateItem(obj, index);
    writeValue(address, arrayType->elementType,
               arrayType->elementStorageType,
               arrayType->elementObjectType, gc);
}


Object** itemAddress(char* arrayData,ArrayType* type,size_t index) {
    const auto address = locateItem(arrayData,type, index);
    return reinterpret_cast<Object **>(address);
}
Object** itemAddress(Object* array, const size_t index) {
    const auto [_, address] = locateItem(array, index);
    return reinterpret_cast<Object **>(address);
}

[[nodiscard]] GcValue readItem(char* objData, const ArrayType* type, const size_t index) {
    const auto address = locateItem(objData,type, index);
    return readValue(address, type->elementType,
                     type->elementStorageType);
}

GcValue readItem(Object* obj, const size_t index) {
    const auto [arrayType, address] = locateItem(obj, index);
    return readValue(address, arrayType->elementType,
                     arrayType->elementStorageType);
}

void Object::print() {
    std::unordered_set<const Object*> visited;
    printObject(this, std::cout, visited);
    std::cout << '\n';
}

/**
 * @param recursive 是否递归的遍历; 如果是 value object 应该默认处理
 * @param src   cur_obj可能是 value object， src 是它所处的 Object
 * @param curObjData 当前遍历的对象数据起始地址
 * @param type
 * @param fieldVisitor
 */
void walkObjectField(const bool recursive,Object* src,  char * curObjData,BaseType* type, FieldVisitor &fieldVisitor){
    if (src == nullptr || curObjData == nullptr) {
        return;
    }

    if (type == nullptr) {
        return;
    }
    if (const auto* objType = dynamic_cast<Type*>(type)) {
        for (size_t i = 0; i < objType->fields.size(); ++i) {
            const Field* f = nullptr;
            if (f = objType->fields[i]; f == nullptr) {
                continue;
            }
            if (const GcValue v = readField(curObjData,objType, i); v.type == OBJECT) {
                //fieldVisitor只需要处理指针类型，标记时使用src， 因为obj可能是src的一部分
                // 此时obj没有对象头, gc标记时不需要考虑obj
                if (f->storageType == POINTER) {
                    fieldVisitor(src,curObjData,type, i, static_cast<Object*>(v.value.obj),true);
                }

                if (f->storageType == POINTER && recursive && v.value.obj) {
                    const auto walk = static_cast<Object*>(v.value.obj);
                    walkObjectField(true,walk,objectData(walk),walk->type,fieldVisitor);
                } else if (f->storageType != POINTER) {
                    //此时的地址是 src内部地址，v.value.obj绝不为空
                    walkObjectField(true,src,static_cast<char *>(v.value.obj),f->objectType,fieldVisitor);
                }
            }
        }
    } else if (const auto* arrayType = dynamic_cast<ArrayType*>(type)) {
            const bool elementIsPointer = arrayType->elementStorageType == POINTER;
            for (uint32_t i = 0; i < arrayType->length; ++i) {
                if (const GcValue v = readItem(curObjData,arrayType, i); v.type == OBJECT) {
                    if (elementIsPointer) {
                        fieldVisitor(src,curObjData,type, i, static_cast<Object*>(v.value.obj),false);
                    }
                    if (elementIsPointer && recursive && v.value.obj) {
                        const auto walk = static_cast<Object*>(v.value.obj);
                        walkObjectField(true,walk,objectData(walk),arrayType->elementObjectType,fieldVisitor);
                    }
                    else if (!elementIsPointer) {
                        walkObjectField(true,src,static_cast<char *>(v.value.obj),arrayType->elementObjectType,fieldVisitor);
                    }
                }
            }
    }
}

void walkObjectField(bool recursive,Object* src, FieldVisitor &fieldVisitor) {
    walkObjectField(recursive,src,objectData(src),src->type,fieldVisitor);
}

static constexpr int kMinSleepUs = 20;
static constexpr int kMaxSleepUs = 1000;
static constexpr int kSpinLimit = 1000;
void waitObjForwardNotIs(const Object *obj,const Object* forwarding) {
    //先进行自旋
    int spin = 0;
    while (obj->forwarding.load(std::memory_order_acquire) == forwarding) {
        if (spin < kSpinLimit) {
            ++spin;
            //避免空转
            std::this_thread::yield();
            continue;
        }

        thread_local int backOff = kMinSleepUs;
        std::this_thread::sleep_for(
            std::chrono::microseconds(backOff)
        );
        // 指数增长，但不超过 1ms
        backOff = std::min(backOff * 2, kMaxSleepUs);
    }
}
void waitObjForwardIs(const Object *obj,const Object* forwarding) {
    //先进行自旋
    int spin = 0;
    while (obj->forwarding.load(std::memory_order_acquire) != forwarding) {
        if (spin < kSpinLimit) {
            ++spin;
            //避免空转
            std::this_thread::yield();
            continue;
        }

        thread_local int backOff = kMinSleepUs;

        std::this_thread::sleep_for(
            std::chrono::microseconds(backOff)
        );

        // 指数增长，但不超过 1ms
        backOff = std::min(backOff * 2, kMaxSleepUs);
    }

}
