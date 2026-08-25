#ifndef GC_REMEMBERED_SET_H
#define GC_REMEMBERED_SET_H

#include "object.h"
#include <unordered_set>
#include <mutex>
#include <unordered_map>
#include <thread>
#include <shared_mutex>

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
        // 不持有锁地执行回调
        for (auto* obj : set) {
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


class ThreadLocalRememberedSet {
public:
    using Set = std::unordered_set<Object*>;

    void add(Object* obj) {
        local().insert(obj);
    }

    void remove(Object* obj) {
        local().erase(obj);
    }

    bool contains(Object* obj)  {
        return local().count(obj) > 0;
    }


    template <typename Visitor>
    void forEach(Visitor visitor) {
        for (auto& [tid, set] : allSets) {
            for (auto* obj : set) {
                visitor(obj);
            }
        }
    }

    void clear() {
        for (auto& [tid, set] : allSets) {
            set.clear();
        }
    }

    [[nodiscard]] size_t size() const {
        size_t total = 0;
        for (auto& [tid, set] : allSets) {
            total += set.size();
        }
        return total;
    }

private:
    Set& local() {
        const auto tid = std::this_thread::get_id();
        auto& set = allSets[tid];
        return set;
    }
    std::unordered_map<std::thread::id, Set> allSets;
};
#endif // GC_REMEMBERED_SET_H
