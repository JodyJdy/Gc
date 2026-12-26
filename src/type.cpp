
#include "type.h"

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

size_t ArrayType::elementSize() const {
    if (this->elementStorageType == POINTER) {
        return POINTER_SIZE;
    }
    if (this->elementType == OBJECT) {
        return this->elementObjectType != nullptr &&
                       this->elementObjectType != SELF_TYPE
                   ? this->elementObjectType->space()
                   : 0;
    }
    return this->elementType < TYPE_NUM ? SPACES[this->elementType] : 0;
}

size_t ArrayType::space() const {
    return length * this->elementSize();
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
    const auto t = new Type(std::move(name), std::move(fields));
    //延迟填充自引用类型
    for (const auto& field : t->fields) {
        if (field->objectType == SELF_TYPE) {
            field->objectType = t;
        }
    }
    return t;
}

ArrayType* makeArrayType(std::string name, const uint32_t length,
                         const uint8_t elementType,
                         const uint8_t elementStorageType,
                         BaseType* elementObjectType) {
    return new ArrayType(std::move(name), length, elementType,
                         elementStorageType, elementObjectType);
}
