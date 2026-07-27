#ifndef GC_HEAP_H
#define GC_HEAP_H

#include "type.h"
#include "object.h"
#include "mutator.h"

class Heap {
public:
    virtual ~Heap() = default;

    Heap(const Heap&) = delete;
    Heap& operator=(const Heap&) = delete;

    virtual Object* allocate(BaseType* type) = 0;

    virtual void collect(MutatorManager& manager) = 0;

    [[nodiscard]] virtual size_t usedBytes() const = 0;
    [[nodiscard]] virtual size_t totalBytes() const = 0;
    [[nodiscard]] virtual size_t objectCount() const = 0;

protected:
    Heap() = default;
};

#endif
