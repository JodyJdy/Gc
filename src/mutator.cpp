#include "../include/mutator.h"


int randomRange(int n)
{
    if (n <= 0)
    {
        throw std::invalid_argument("n must be positive integer");
    }
    static std::random_device rd;
    static std::mt19937 gen(rd());
    std::uniform_int_distribution dist(0, n - 1);
    return dist(gen);
}

Object** pick_random_field(Object* obj) {
    if (!obj) {
        return nullptr;
    }
    BaseType *type = obj->type;

    int index;
    if (const auto *t1 = dynamic_cast<Type *>(type))
    {
        index = randomRange(t1->fields.size());
        do
        {
            if (t1->fields[index]->storageType == POINTER)
            {
                break;
            }
            index = (index + 1) % t1->fields.size();
        } while (true);
        return field_address(obj,index);
    }

    if (const auto *t2 = dynamic_cast<ArrayType *>(type))
    {
        if (t2->elementType != OBJECT || t2->elementStorageType != POINTER) {
            return nullptr;
        }
        index = randomRange(t2->length);
        return item_address(obj,index);
    }
    return nullptr;
}
