//
// Created by 11542 on 2026/7/26.
//

#include "../include/type.h"

size_t Field::space() const {
    if (storageType == POINTER) {
        return POINTER_SIZE;
    }

    if (type == OBJECT) {
        return objectType != nullptr && objectType != SELF_TYPE
                   ? objectType->space()
                   : 0;
    }

    return type < TYPE_NUM ? SPACES[type] : 0;
}

void Type::computeOffsets() {
    fieldOffsets.resize(fields.size());
    cachedSpace = 0;
    for (size_t i = 0; i < fields.size(); ++i) {
        fieldOffsets[i] = cachedSpace;
        if (fields[i] != nullptr) {
            cachedSpace += fields[i]->space();
        }
    }
}

size_t Type::space() const {
    return cachedSpace;
}

size_t ArrayType::space() const {
    if (elementStorageType == POINTER) {
        return length * POINTER_SIZE;
    }

    const size_t elementSpace = elementType == OBJECT
                                    ? (elementObjectType != nullptr &&
                                               elementObjectType != SELF_TYPE
                                           ? elementObjectType->space()
                                           : 0)
                                    : (elementType < TYPE_NUM
                                           ? SPACES[elementType]
                                           : 0);
    return length * elementSpace;
}

Field* makeField(std::string name, const uint8_t type,
                 const uint8_t storageType) {
    return new Field(std::move(name), type, storageType);
}

Field* makeObjectField(std::string name, BaseType* objectType,
                       const uint8_t storageType) {
    return new Field(std::move(name), OBJECT, storageType, objectType);
}

Field* makeSelfField(std::string name, const uint8_t storageType) {
    return makeObjectField(std::move(name), SELF_TYPE, storageType);
}

Type* makeType(std::string name, std::vector<Field*> fields) {
    return new Type(std::move(name), std::move(fields));
}

ArrayType* makeArrayType(std::string name, const uint32_t length,
                         const uint8_t elementType,
                         const uint8_t elementStorageType,
                         BaseType* elementObjectType) {
    return new ArrayType(std::move(name), length, elementType,
                         elementStorageType, elementObjectType);
}
