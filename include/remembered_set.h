#ifndef GC_REMEMBERED_SET_H
#define GC_REMEMBERED_SET_H

#include "object.h"
#include <unordered_set>
#include <mutex>
#include <vector>

class RememberedSet {
public:
    void add(Object* obj) {
        std::lock_guard<std::mutex> lock(mtx);
        set.insert(obj);
    }

    void remove(Object* obj) {
        std::lock_guard<std::mutex> lock(mtx);
        set.erase(obj);
    }

    bool contains(Object* obj) const {
        std::lock_guard<std::mutex> lock(mtx);
        return set.count(obj) > 0;
    }

    template<typename Visitor>
    void forEach(Visitor visitor) {
        // 拷贝一份快照，避免在持锁期间调用外部代码
        std::vector<Object*> snapshot;
        {
            std::lock_guard<std::mutex> lock(mtx);
            snapshot.reserve(set.size());
            for (auto* obj : set) {
                snapshot.push_back(obj);
            }
        }

        // 不持有锁地执行回调
        for (auto* obj : snapshot) {
            visitor(obj);
        }
    }

    void clear() {
        std::lock_guard<std::mutex> lock(mtx);
        set.clear();
    }

    [[nodiscard]] size_t size() const {
        std::lock_guard<std::mutex> lock(mtx);
        return set.size();
    }

private:
    std::unordered_set<Object*> set;
    mutable std::mutex mtx;
};

#endif // GC_REMEMBERED_SET_H
