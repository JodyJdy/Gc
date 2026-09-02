
#ifndef GC_MUTATOR_H
#define GC_MUTATOR_H

#include "type.h"
#include "object.h"
#include <vector>
#include <random>
#include <thread>
#include <functional>
#include <mutex>
#include <condition_variable>
#include <sstream>
#include <string>



// 带权重随机数生成器
class WeightRandom
{
private:
    std::vector<int> items;
    std::vector<int> prefixSum;
    std::mt19937 rng;

public:
    WeightRandom(const std::vector<int> &vals, const std::vector<int> &weights)
    {
        items = vals;
        int sum = 0;
        for (const int w : weights)
        {
            sum += w;
            prefixSum.push_back(sum);
        }
        std::random_device rd;
        rng.seed(rd());
    }

    int next()
    {
        std::uniform_int_distribution<int> dist(1, prefixSum.back());
        int randVal = dist(rng);

        size_t left = 0, right = prefixSum.size();
        while (left < right)
        {
            size_t mid = (left + right) / 2;
            if (prefixSum[mid] < randVal)
            {
                left = mid + 1;
            }
            else
            {
                right = mid;
            }
        }
        return items[left];
    }
};

int randomRange(int n);

#define MAX_FRAME_SIZE 20

struct Frame
{
    Frame *prev = nullptr;
    Frame *next = nullptr;
    std::vector<Object *> stack;

    explicit Frame(Frame *prev) : prev(prev)
    {
        stack.reserve(MAX_FRAME_SIZE);
    }
};

enum Mutator_Action
{
    ALLOC_OBJ,
    DELETE_OBJ,
    READ_OBJ_FIELD,
    WRITE_OBJ_FIELD,
    WRITE_OBJ,
    CREATE_FRAME,
    DELETE_FRAME,
};

inline const char* actionName(const int action) {
    switch (action) {
        case ALLOC_OBJ:    return "ALLOC";
        case DELETE_OBJ:   return "DELETE";
        case WRITE_OBJ:    return "WRITE";
        case CREATE_FRAME: return "NEW_FRAME";
        case DELETE_FRAME: return "DEL_FRAME";
        default:           return "UNKNOWN";
    }
}

/**
 * 用于管理 stw,gc 涉及到的变量
 */
struct STWController
{
    std::mutex stwMtx;
    std::condition_variable stw;
    std::condition_variable allStopped;
    std::condition_variable allStart;

    bool stopRequested = false;
    std::atomic<size_t> stoppedCount = 0;
    std::atomic<size_t> startCount = 0;
    std::atomic<size_t> activeMutators = 0;

    std::atomic<bool> executeGc = false;
    std::mutex gcMtx;
    std::condition_variable gcWait;
};

#define SLEEP_MS 100

#define MUTATOR_LOG_VERBOSE

struct MutatorLogger {
    static std::mutex& coutMtx() {
        static std::mutex m;
        return m;
    }
};

/**
 *从 对象/数组 随机的选取一个 可以写入对象的field
 */
Object** pickRandomField(Object* obj);

#define MUTATOR_LOG(id, msg) //do {                                    \
     std::lock_guard<std::mutex> _l(MutatorLogger::coutMtx());        \
    std::cout << "[Mutator " << (id) << "] " << msg << std::endl;    \
} while (0)


struct Mutator;
class MutatorManager;
class Heap;

//全局mutator
extern std::vector<Mutator> mutators;

struct Mutator
{
    size_t id = 0;
    Frame *frame = nullptr;
    STWController &ctrl;
    bool exit = false;
    MutatorManager* manager = nullptr;

    explicit Mutator(STWController &ctrl, size_t id = 0);

    std::function<Object *()> alloc = nullptr;
    std::function<Object* (Object **)> readBarrier = nullptr;
    std::function<void(Object*, Object **, Object *)> writeBarrier = nullptr;

    void setManager(MutatorManager* m);

    void createFrame();
    void deleteFrame();

    void readObjField() const;
    void writeObj() const;
    void writeObjField() const;

    void addObj(Object* obj);
    void allocObj();
    void deleteObj() const;

    void stopTheWorld() const;

    Object* randomAliveObj() const;

    Object* callAlloc() const;

    void run();
};

class MutatorManager
{
public:
    explicit MutatorManager(size_t numMutators, Heap* heap,
                            const std::function<Object *()> &alloc = nullptr);

    void start();
    void stopTheWorld();
    void resumeAll();
    void stopAll();
    void collect();
    ~MutatorManager();

private:
    bool exit = false;
    STWController controller;
    std::vector<std::thread> threads;
    Heap* heap = nullptr;

    bool currentThreadIsMutator() const;
};
#endif
