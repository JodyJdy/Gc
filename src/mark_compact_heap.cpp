#include "../include/mark_compact_heap.h"

MarkCompactHeap::MarkCompactHeap(const size_t heapSize) {
    heapStart =  new char[heapSize];
    heapEnd = heapStart + heapSize;
    totalSize = heapSize;
    std::memset(heapStart, 0, heapSize);
}

MarkCompactHeap::~MarkCompactHeap() {
    delete[] heapStart;
}

template <typename Visitor>
void MarkCompactHeap::walkHeap(Visitor visitor) const {
    char* cursor = heapStart;
    char* end = heapStart + allocSize;
    while(cursor < end){
        if (cursor >= end) {
            break;
        }
        if (auto* obj = reinterpret_cast<Object*>(cursor);obj->type != nullptr) {
            const size_t sz = objectSize(obj->type);
            visitor(obj);
            cursor += sz;
        } else {
            cursor += OBJECT_ALIGNMENT;
        }
    }
}

Object* MarkCompactHeap::allocate(BaseType* type) {
    const size_t size = objectSize(type);
    if(allocSize + size > totalSize){
        return nullptr;
    }
    //使用bump the pointer 分配内存
    const auto mem =static_cast<void *>(heapStart + allocSize);
    allocSize+= size;
    return initializeObject(mem, type);
}

bool MarkCompactHeap::isInHeap(const void* ptr) const {
    const auto p = static_cast<const char*>(ptr);
    return p >= heapStart && p < heapEnd;
}

void MarkCompactHeap::markObject(Object* obj) {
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

void MarkCompactHeap::markPhase(const MutatorManager& manager) {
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
                //引用了from区域中的对象
                if(const Object* fi= static_cast<Object*>(v.value.obj); fi && fi->forwarding){
                    write_field(obj,i,GcValue(fi->forwarding));
                }
            }
        }
    } else if (const auto* a = dynamic_cast<ArrayType*>(type)) {
        if (a->elementStorageType == POINTER) {
            for (uint32_t i = 0; i < a->length; ++i) {
                if (const GcValue v = read_item(obj, i); v.type == OBJECT) {
                    //引用了from区域中的对象
                    if(const auto fi= static_cast<Object*>(v.value.obj); fi && fi->forwarding){
                        write_item(obj,i,GcValue(fi->forwarding));
                    }
                }
            }
        }
    }
}
void MarkCompactHeap::calForwardingAddress(){
    //记录下一个可用的地址
    size_t available_pos = 0;
    walkHeap([this,&available_pos](Object* obj) {
        //只计算头部地址，不移动对象
        if (obj->color == ObjectColor::BLACK) {
            const size_t size = objectSize(obj->type);
            obj->forwarding = reinterpret_cast<Object *>(heapStart + available_pos);
            available_pos+= size;
        } 
    });
}

void MarkCompactHeap::movingPhase()  {
    size_t available_pos = 0;
    //按照头部的地址将对象移动
    walkHeap([&available_pos](Object* obj) {
        if (obj->color == ObjectColor::BLACK) {
            const size_t size = objectSize(obj->type);
            Object* forwarding = obj->forwarding;
            memcpy(forwarding,obj,size);
            forwarding->forwarding = nullptr;
            //在对象移动后，再修改颜色
            forwarding->color = ObjectColor::WHITE;
            available_pos+=size;
        } 
    });
    allocSize = available_pos;
}


void MarkCompactHeap::collect(MutatorManager& manager) {
    std::cout << "[GC MarkCompact] Collecting... used=" << usedBytes()
              << "/" << totalSize << " objects=" << objectCount() << std::endl;

    // manager.stop_the_world();
    markPhase(manager);
    //标记完后，计算对象移动到的地址
    calForwardingAddress();
    //在对象移动前，修正每个对象的引用为移动后的地
    walkHeap([](Object* obj) {
        fixHeap(obj);
    });
    //修正栈中对象的引用
    fixStack(manager);
    //移动对象
    movingPhase();
    std::cout << "[GC MarkCompact] Done. used=" << usedBytes()
              << "/" << totalSize << " objects=" << objectCount() << std::endl;
    manager.resume_all();
}

size_t MarkCompactHeap::usedBytes() const {
    return allocSize;
}

size_t MarkCompactHeap::totalBytes() const {
    return totalSize;
}

size_t MarkCompactHeap::objectCount() const {
    size_t count = 0;
    walkHeap([&count](Object* obj) {
        ++count;
    });
    return count;
}
