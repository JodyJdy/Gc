
#ifndef GC_MUTATOR_H
#define GC_MUTATOR_H

#include "type.h"
#include "object.h"
#include <vector>
#include <iostream>
#include <random>
#include <thread>
#include <chrono>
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

// 用于停止所有的Mutator
struct STWController
{
    std::mutex mtx;
    std::condition_variable stw;
    std::condition_variable allStopped;
    std::condition_variable all_start;

    bool stop_requested = false;
    size_t stopped_count = 0;
    size_t start_count = 0;
    size_t total_mutators = 0;
};

#define SLEEP_MS 1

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
//全局mutator
extern std::vector<Mutator> mutators;

struct Mutator
{
    size_t id = 0;
    Frame *frame = nullptr;
    STWController &ctrl;
    bool exit = false;
    std::unique_ptr<std::recursive_mutex> mtx =
        std::make_unique<std::recursive_mutex>();

    explicit Mutator(STWController &ctrl, const size_t id = 0) : id(id), ctrl(ctrl)
    {
    }

    std::function<Object *()> alloc = nullptr;
    std::function<Object* (Object **)> readBarrier = nullptr;
    std::function<void(Object*,Object **,Object *)> writeBarrier = nullptr;

    void createFrame()
    {
        if (frame && frame->stack.size() < MAX_FRAME_SIZE / 2)
        {
            return;
        }
        const auto new_f = new Frame(frame);
        if(frame){
            frame->next = new_f;
        }
        frame = new_f;
#ifdef MUTATOR_LOG_VERBOSE
        MUTATOR_LOG(id, "create frame (stack.cap=" << frame->stack.capacity() << ")");
#endif
    }

    void deleteFrame()
    {
        if (!frame || !frame->prev || frame->stack.size() < MAX_FRAME_SIZE / 2)
        {
            return;
        }
        const Frame *delF = frame;
        frame->prev->next = nullptr;
        frame = frame->prev;
        delete delF;
#ifdef MUTATOR_LOG_VERBOSE
        MUTATOR_LOG(id, "delete frame");
#endif
    }

    void readObjField() const {
        if (!frame || frame->stack.empty() || !readBarrier)
        {
            return;
        }
        if (frame->stack.size() == 0) {
            return;
        }
        const int pick = randomRange(frame->stack.size());
        Object* obj =clearMark(frame->stack[pick]);

        if (!obj) {
            return;
        }

        Object** ref = pickRandomField(obj);
        if (!ref) {
            return;
        }
        #ifdef MUTATOR_LOG_VERBOSE
            MUTATOR_LOG(id, "read stack[" << pick<<"] obj field");
        #endif
        //读完后的内容更新stack
        if (frame->stack.size() ==0) {
            return;
        }
        frame->stack[randomRange(frame->stack.size())] =  readBarrier(ref);
    }

    void writeObj() const {
        if (!frame || frame->stack.empty())
        {
            return;
        }
        const int src = randomRange(frame->stack.size());
        Object* &obj = frame->stack[src];
        if (!obj) {
            return;
        }
        #ifdef MUTATOR_LOG_VERBOSE
                MUTATOR_LOG(id, "write obj [" << src<<"]");
        #endif
        //更新栈里面的内容不添加写屏障
        obj = alloc();
    }

    void writeObjField() const {
        if (!frame || frame->stack.empty())
        {
            return;
        }
        const int src = randomRange(frame->stack.size());
        Object* obj = clearMark(frame->stack[src]);
        if (!obj) {
            return;
        }
        Object** ref = pickRandomField(obj);
        Object* dst =mutators[randomRange(mutators.size())].randomAliveObj();
#ifdef MUTATOR_LOG_VERBOSE
        MUTATOR_LOG(id, "write field [" << src << "] dst=" << dst);
#endif
        writeBarrier(obj,ref,dst);
    }

    void addObj(Object* obj){
        if (!frame)
        {
            this->createFrame();
        }
        if (frame->stack.size() == frame->stack.capacity())
        {
            this->createFrame();
        }
        this->frame->stack.push_back(obj);
    }

    void allocObj()
    {
        if (Object* obj = alloc()) {
            addObj(obj);
#ifdef MUTATOR_LOG_VERBOSE
            MUTATOR_LOG(id, "alloc " << (obj->type ? obj->type->name : "?")
                          << " (stack.size=" << this->frame->stack.size() << ")");
#endif
        } else {
            MUTATOR_LOG(id, "alloc FAILED: heap exhausted");
        }
    }
    void deleteObj() const {
        if (!frame || frame->stack.empty())
        {
            return;
        }
        const int pick = randomRange(frame->stack.size());
#ifdef MUTATOR_LOG_VERBOSE
        MUTATOR_LOG(id, "delete obj[" << pick << "/" << frame->stack.size() << "]");
#endif
        frame->stack[pick] = nullptr;
    }

    void stopTheWorld() const {
        if (!ctrl.stop_requested)
        {
            return;
        }
        std::unique_lock<std::mutex> lock(ctrl.mtx);
        ctrl.stopped_count++;
        //所有Mutator全部停止
        if (ctrl.stopped_count == ctrl.total_mutators)
        {
            ctrl.allStopped.notify_one();
        }
        ctrl.stw.wait(lock, [this] { return !ctrl.stop_requested; });
        ctrl.start_count++;
        //所有Mutator全部启动
        if(ctrl.start_count == ctrl.total_mutators){
            ctrl.all_start.notify_one();
        }

    }

    Object* randomAliveObj() const {
        if (!frame || frame->stack.empty())
        {
            return nullptr;
        }
        if (frame->stack.size() == 0) {
            throw std::runtime_error("randomAliveObj: stack empty");
            return nullptr;
        }
        const int pick = randomRange(frame->stack.size());
        Object* obj = clearMark(frame->stack[pick]);
        if(!obj){
            return nullptr;
        }
        Object** ref = pickRandomField(obj);
        //writeObjField中写入的内容一定是经过了读屏障的
        return readBarrier(ref);
    }

    void run()
    {
        const std::vector<int> actions{ALLOC_OBJ,DELETE_OBJ,READ_OBJ_FIELD, WRITE_OBJ_FIELD, WRITE_OBJ, CREATE_FRAME, DELETE_FRAME};
        const std::vector<int> weights{15,10,20,20,15,5, 5};
        WeightRandom action_generator(actions, weights);

        MUTATOR_LOG(id, "started");
        while (!exit)
        {
            const int action = action_generator.next();
            if (!this->frame)
            {
                this->createFrame();
            }
            switch (action)
            {
            case ALLOC_OBJ:
                this->allocObj();
                break;
            case DELETE_OBJ:
                this->deleteObj();
                break;
            case READ_OBJ_FIELD:
                this->readObjField();
                break;
            case WRITE_OBJ:
                this->writeObj();
                break;
            case WRITE_OBJ_FIELD:
                this->writeObjField();
                break;
            case CREATE_FRAME:
                this->createFrame();
                break;
            case DELETE_FRAME:
                this->deleteFrame();
                break;
            default:
                break;
            }
            stopTheWorld();
            std::this_thread::sleep_for(std::chrono::milliseconds(SLEEP_MS));
        }

        MUTATOR_LOG(id, "exit");
    }
};

class MutatorManager
{
public:
    explicit MutatorManager(const size_t numMutators, const std::function<Object *()> &alloc = nullptr, const std::function<Object* (Object **)> &readBarrier = nullptr,
                            const std::function<void(Object*,Object **, Object *)> &writeBarrier = nullptr)
    {
        controller.total_mutators = numMutators;
        mutators.clear();
        mutators.reserve(numMutators);
        for (size_t i = 0; i < numMutators; ++i)
        {
            mutators.emplace_back(controller,i);
            mutators.back().alloc = alloc;
            mutators.back().readBarrier = readBarrier;
            mutators.back().writeBarrier = writeBarrier;
        }
    }

    void start()
    {
        {
            std::lock_guard l(MutatorLogger::coutMtx());
            std::cout << "[MutatorManager] starting " << mutators.size() << " mutator(s)" << std::endl;
        }
        for (auto &m : mutators)
        {
            threads.emplace_back([&m] { m.run(); });
        }
    }

    void stopTheWorld()
    {
        if (exit) {
            return;
        }
        std::unique_lock lock(controller.mtx);
        {
            std::lock_guard<std::mutex> l(MutatorLogger::coutMtx());
            std::cout << "[MutatorManager] STW: pausing " << controller.total_mutators << " mutator(s)" << std::endl;
        }
        controller.stop_requested = true;
        controller.stopped_count = 0;
        controller.start_count = 0;
        controller.allStopped.wait(lock, [this]
                                    { return controller.stopped_count == controller.total_mutators; });
        {
            std::lock_guard<std::mutex> l(MutatorLogger::coutMtx());
            std::cout << "[MutatorManager] STW: all paused" << std::endl;
        }
    }

    void resumeAll()
    {
        if (exit) {
            return;
        }
        std::unique_lock lock(controller.mtx);
        controller.stop_requested = false;
        controller.stw.notify_all();
        //等待所有Mutator都启动后才能执行后续操作
        controller.all_start.wait(lock, [this]
                                    { return controller.start_count == controller.total_mutators; });
        {
            std::lock_guard<std::mutex> l(MutatorLogger::coutMtx());
            std::cout << "[MutatorManager] STW: resuming all mutator(s)" << std::endl;
        }
    }

    void stopAll(){
        for (auto& m : mutators) {
            m.exit = true;
        }
        for (auto& t : threads) {
           t.join();
        }
        threads.clear();
        exit = true;
    }

    ~MutatorManager() {
        stopAll();
    }

private:
    bool exit = false;
    STWController controller;
    std::vector<std::thread> threads;
};

#endif
