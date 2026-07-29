#include "../include/mark_copy_heap.h"

MarkCopyHeap::MarkCopyHeap(const size_t heapSize) {
    heapStart =  new char[heapSize];
    const auto addr = reinterpret_cast<uintptr_t>(heapStart);
    const size_t padding = ADDR_PADDING(addr);
    fromStart = heapStart + padding;
    //semiSize 要考虑对齐, 从而fromStart,toEnd的起始地址都是对齐的
    semiSize = (((heapSize - padding) / OBJECT_ALIGNMENT) * OBJECT_ALIGNMENT) / 2;
    fromEnd = fromStart + semiSize;
    toStart = fromEnd;
    toEnd = toStart + semiSize;
    std::memset(fromStart, 0, heapSize);
}

MarkCopyHeap::~MarkCopyHeap() {
    delete[] heapStart;
}

template <typename Visitor>
void MarkCopyHeap::walkHeap(char* start,Visitor visitor) const {
    char* cursor = start;
    char* end = start + semiSize;
    while(cursor < end){
        const auto addr = reinterpret_cast<uintptr_t>(cursor);
        const size_t padding = ADDR_PADDING(addr);
        cursor += padding;
        if (cursor >= end) {
            break;
        }
        if (auto* obj = reinterpret_cast<Object*>(cursor); obj->type != nullptr) {
            const size_t sz = objectSize(obj->type);
            visitor(obj);
            cursor += sz;
        } else {
            cursor += OBJECT_ALIGNMENT;
        }
    }
}

Object* MarkCopyHeap::allocate(BaseType* type) {
    const size_t size = objectSize(type);
    if(allocSize + size > semiSize){
        return nullptr;
    }
    //使用bump the pointer 分配内存
    void* mem =(void*)(fromStart + allocSize); 
    allocSize+= size;
    return initializeObject(mem, type);
}

bool MarkCopyHeap::isInHeap(const void* ptr) const {
    const auto p = static_cast<const char*>(ptr);
    return p >= fromStart && p < fromEnd;
}

void MarkCopyHeap::markObject(Object* obj) {
    if (obj == nullptr || !isInHeap(obj)) {
        return;
    }
    //如果是黑色的直接忽略，不在迭代，防止递归
    if (obj->color == ObjectColor::BLACK) {
        return;
    }
    obj->color = ObjectColor::BLACK;
    BaseType* type = obj->type;
    if (type == nullptr || type == SELF_TYPE) {
        return;
    }
    if (const auto* t = dynamic_cast<Type*>(type)) {
        for (size_t i = 0; i < t->fields.size(); ++i) {
            if (const Field* f = t->fields[i]; f == nullptr || f->storageType != POINTER) {
                continue;
            }
            if (const GcValue v = read_field(obj, i); v.type == OBJECT) {
                markObject(static_cast<Object*>(v.value.obj));
            }
        }
    } else if (const auto* a = dynamic_cast<ArrayType*>(type)) {
        if (a->elementStorageType == POINTER) {
            for (uint32_t i = 0; i < a->length; ++i) {
                if (const GcValue v = read_item(obj, i); v.type == OBJECT) {
                    markObject(static_cast<Object*>(v.value.obj));
                }
            }
        }
    }
}

void MarkCopyHeap::markPhase(const MutatorManager& manager) {
    for (auto& m : manager.mutators) {
        for (const Frame* f = m.frame; f != nullptr; f = f->prev) {
            for (Object* obj : f->stack) {
                markObject(obj);
            }
        }
    }
}
//修正栈中的引用
static void fixStack(const MutatorManager& manager){
    for (auto& m : manager.mutators) {
        for (Frame* f = m.frame; f != nullptr; f = f->prev) {
            for (Object*& obj : f->stack) {
                //含有转发地址，说明在from区域
                if(obj != nullptr && obj->forwarding){
                    obj = obj->forwarding;
                }
            }
        }
    }
} 
static void fixHeap(Object* obj) {
    if (obj == nullptr) {
        return;
    }
    BaseType* type = obj->type;
    if (type == nullptr || type == SELF_TYPE) {
        return;
    }
    if (const auto* t = dynamic_cast<Type*>(type)) {
        for (size_t i = 0; i < t->fields.size(); ++i) {
            if (const Field* f = t->fields[i]; f == nullptr || f->storageType != POINTER) {
                continue;
            }
            if (const GcValue v = read_field(obj, i); v.type == OBJECT) {
                Object* fi= static_cast<Object*>(v.value.obj);
                //引用了from区域中的对象
                if(fi && fi->forwarding){
                    write_field(obj,i,GcValue((void*)fi->forwarding));
                }
            }
        }
    } else if (const auto* a = dynamic_cast<ArrayType*>(type)) {
        if (a->elementStorageType == POINTER) {
            for (uint32_t i = 0; i < a->length; ++i) {
                if (const GcValue v = read_item(obj, i); v.type == OBJECT) {
                    Object* fi= static_cast<Object*>(v.value.obj);
                    //引用了from区域中的对象
                    if(fi && fi->forwarding){
                        write_item(obj,i,GcValue((void*)fi->forwarding));
                    }
                }
            }
        }
    }
}


void MarkCopyHeap::copyPhase(){
    //记录下一个可用的地址
    size_t available_pos = 0;

    walkHeap(fromStart,[this,&available_pos](Object* obj) {
        //将存活的对象复制到另一个区域
        if (obj->color == ObjectColor::BLACK) {
            const size_t size = objectSize(obj->type);
            obj->color = ObjectColor::WHITE;
            obj->forwarding = (Object*)(toStart + available_pos);
            std:memcpy(obj->forwarding,obj,size);
            obj->forwarding->forwarding = nullptr;
            available_pos+= size;
        } 
    });
}


void MarkCopyHeap::collect(MutatorManager& manager) {
    std::cout << "[GC MarkCopy] Collecting... used=" << usedBytes()
              << "/" << semiSize << " objects=" << objectCount() << std::endl;

    manager.stop_the_world();
    markPhase(manager);
    copyPhase();
    fixStack(manager);
    //修正to区域中的引用，不应该持有from区域的引用
    walkHeap(toStart,[this](Object* obj) {
        fixHeap(obj);
    });
    switch_heap();
    std::cout << "[GC MarkCopy] Done. used=" << usedBytes()
              << "/" << semiSize << " objects=" << objectCount() << std::endl;
    manager.resume_all();
}

size_t MarkCopyHeap::usedBytes() const {
    size_t used = 0;
    walkHeap(fromStart,[&used](const Object* obj) {
        used += objectSize(obj->type);
    });
    return used;
}

size_t MarkCopyHeap::totalBytes() const {
    return semiSize;
}

size_t MarkCopyHeap::objectCount() const {
    size_t count = 0;
    walkHeap(fromStart,[&count](Object* obj) {
        ++count;
    });
    return count;
}
