//
// Created by 11542 on 2026/7/26.
//
#include "../include/object.h"

#include <cstring>
#include <iostream>
#include <new>
#include <stdexcept>
#include <unordered_set>

namespace {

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
    const size_t elementSize = arrayType.elementStorageType == POINTER
                                   ? POINTER_SIZE
                                   : arrayType.elementType == OBJECT
                                         ? (arrayType.elementObjectType != nullptr &&
                                            arrayType.elementObjectType != SELF_TYPE
                                                ? arrayType.elementObjectType->space()
                                                : 0)
                                         : arrayType.elementType < TYPE_NUM
                                               ? SPACES[arrayType.elementType]
                                               : 0;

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
        size_t offset = 0;
        for (const Field* field : objectType->fields) {
            if (field != nullptr) {
                initializeFieldData(data + offset, *field);
                offset += field->space();
            }
        }
    } else if (const auto* arrayType = dynamic_cast<const ArrayType*>(type)) {
        initializeArrayData(data, *arrayType);
    }
}

} // namespace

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

namespace {

struct FieldLocation {
    Field* field;
    char* address;
};

FieldLocation locateField(Object* object, const size_t index) {
    const auto* objectType = object != nullptr
                                 ? dynamic_cast<const Type*>(object->type)
                                 : nullptr;
    if (objectType == nullptr || index >= objectType->fields.size() ||
        objectType->fields[index] == nullptr) {
        throw std::out_of_range("Invalid object field index");
    }

    size_t offset = 0;
    for (size_t current = 0; current < index; ++current) {
        if (objectType->fields[current] != nullptr) {
            offset += objectType->fields[current]->space();
        }
    }
    return {objectType->fields[index], objectData(object) + offset};
}

struct ItemLocation {
    const ArrayType* arrayType;
    char* address;
};

size_t arrayElementSpace(const ArrayType& arrayType) {
    if (arrayType.elementStorageType == POINTER) {
        return POINTER_SIZE;
    }
    if (arrayType.elementType == OBJECT) {
        return arrayType.elementObjectType != nullptr &&
                       arrayType.elementObjectType != SELF_TYPE
                   ? arrayType.elementObjectType->space()
                   : 0;
    }
    return arrayType.elementType < TYPE_NUM ? SPACES[arrayType.elementType] : 0;
}

ItemLocation locateItem(Object* object, size_t index) {
    const auto* arrayType = object != nullptr
                                ? dynamic_cast<const ArrayType*>(object->type)
                                : nullptr;
    if (arrayType == nullptr || index >= arrayType->length) {
        throw std::out_of_range("Invalid array item index");
    }
    return {arrayType, objectData(object) + index * arrayElementSpace(*arrayType)};
}

void checkValueType(const GcValue& value, uint8_t expectedType) {
    if (value.type != expectedType) {
        throw std::invalid_argument("GcValue type does not match target type");
    }
}

void writeValue(char* address, uint8_t type, uint8_t storageType,
                BaseType* objectType, const GcValue& value) {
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
            value.value.obj = const_cast<char*>(address);
            break;
        default:
            throw std::invalid_argument("Unknown field type");
    }
    return value;
}

void printTypeData(const BaseType* type, const char* data, std::ostream& output,
                   std::unordered_set<const Object*>& visited);

void printObject(const Object* object, std::ostream& output,
                 std::unordered_set<const Object*>& visited) {
    if (object == nullptr) {
        output << "null";
        return;
    }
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
            printObject(static_cast<const Object*>(value.value.obj), output, visited);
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
        size_t offset = 0;
        bool first = true;
        for (const Field* field : objectType->fields) {
            if (field == nullptr) {
                continue;
            }
            if (!first) {
                output << ", ";
            }
            output << field->name << ':';
            printValue(field->type, field->storageType, field->objectType,
                       data + offset, output, visited);
            offset += field->space();
            first = false;
        }
        output << '}';
    } else if (const auto* arrayType = dynamic_cast<const ArrayType*>(type)) {
        output << arrayType->name << '[';
        const size_t itemSpace = arrayElementSpace(*arrayType);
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

} // namespace

void write_field(Object* obj, const size_t index, const GcValue gc) {
    const auto [field, address] = locateField(obj, index);
    writeValue(address, field->type, field->storageType,
               field->objectType, gc);
}

GcValue read_field(Object* obj, const size_t index) {
    const auto [field, address] = locateField(obj, index);
    return readValue(address, field->type,
                     field->storageType);
}

void write_item(Object* obj, const size_t index, const GcValue gc) {
    const auto [arrayType, address] = locateItem(obj, index);
    writeValue(address, arrayType->elementType,
               arrayType->elementStorageType,
               arrayType->elementObjectType, gc);
}

GcValue read_item(Object* obj, size_t index) {
    const auto [arrayType, address] = locateItem(obj, index);
    return readValue(address, arrayType->elementType,
                     arrayType->elementStorageType);
}

void Object::print() const {
    std::unordered_set<const Object*> visited;
    printObject(this, std::cout, visited);
    std::cout << '\n';
}
