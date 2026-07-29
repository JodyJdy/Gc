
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
    READ_OBJ,
    WRITE_OBJ_FIELD,
    WRITE_OBJ,
    CREATE_FRAME,
    DELETE_FRAME,
};

inline const char* actionName(const int action) {
    switch (action) {
        case ALLOC_OBJ:    return "ALLOC";
        case DELETE_OBJ:   return "DELETE";
        case READ_OBJ:     return "READ";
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
    std::condition_variable all_stopped;
    std::condition_variable all_start;

    bool stop_requested = false;
    size_t stopped_count = 0;
    size_t start_count = 0;
    size_t total_mutators = 0;
};

#define SLEEP_MS 200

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
Object** pick_random_field(Object* obj);

#define MUTATOR_LOG(id, msg) do {                                    \
    std::lock_guard<std::mutex> _l(MutatorLogger::coutMtx());        \
    std::cout << "[Mutator " << (id) << "] " << msg << std::endl;    \
} while (0)

struct Mutator
{
    size_t id = 0;
    Frame *frame = nullptr;
    STWController &ctrl;

    explicit Mutator(STWController &ctrl, const size_t id = 0) : ctrl(ctrl), id(id)
    {
    }

    std::function<Object *()> alloc = nullptr;
    std::function<void (Object **)> read_barrier = nullptr;
    std::function<void(Object **,Object *)> write_barrier = nullptr;

    void create_frame()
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

    void delete_frame()
    {
        if (!frame || !frame->prev || frame->stack.size() >= MAX_FRAME_SIZE / 2)
        {
            return;
        }
        Frame *delete_f = frame;
        frame->prev->next = nullptr;
        frame = frame->prev;
        delete delete_f;
#ifdef MUTATOR_LOG_VERBOSE
        MUTATOR_LOG(id, "delete frame");
#endif
    }

    void read_obj() const {
        if (!frame || frame->stack.empty() || !read_barrier)
        {
            return;
        }
        const int pick = randomRange(frame->stack.size());
        #ifdef MUTATOR_LOG_VERBOSE
            MUTATOR_LOG(id, "read stack[" << pick<<"] obj");
        #endif
       read_barrier(&frame->stack[pick]);
    }

    void read_obj_field()const {
        if (!frame || frame->stack.empty() || !read_barrier)
        {
            return;
        }
        const int pick = randomRange(frame->stack.size());
        Object** ref = pick_random_field(frame->stack[pick]);
        #ifdef MUTATOR_LOG_VERBOSE
            MUTATOR_LOG(id, "read stack[" << pick<<"] obj field");
        #endif
        read_barrier(ref);
    }

    void write_obj() const {
        if (!frame || frame->stack.empty())
        {
            return;
        }
        const int src = randomRange(frame->stack.size());
        #ifdef MUTATOR_LOG_VERBOSE
                MUTATOR_LOG(id, "write obj [" << src<<"]");
        #endif
        write_barrier(&frame->stack[src],alloc());
    }

    void write_obj_field() const {
        if (!frame || frame->stack.empty())
        {
            return;
        }
        const int src = randomRange(frame->stack.size());
        if(!frame->stack[src]){
            return;
        }
        Object** ref = pick_random_field(frame->stack[src]);
        if (!ref) {
            std::cout << "为空" <<std::endl;
            frame->stack[src]->print();
        }
        const int dst = randomRange(frame->stack.size());
#ifdef MUTATOR_LOG_VERBOSE
        MUTATOR_LOG(id, "write field [" << src << "] dst=" << dst);
#endif
        write_barrier(ref, frame->stack[dst]);
    }

    void add_obj(Object* obj){
        if (!frame)
        {
            this->create_frame();
        }
        if (frame->stack.size() == frame->stack.capacity())
        {
            this->create_frame();
        }
        this->frame->stack.push_back(obj);
    }

    void alloc_obj()
    {
        Object* obj = alloc();
        if (obj) {
            add_obj(obj);
#ifdef MUTATOR_LOG_VERBOSE
            MUTATOR_LOG(id, "alloc " << (obj->type ? obj->type->name : "?")
                          << " (stack.size=" << this->frame->stack.size() << ")");
#endif
        } else {
            MUTATOR_LOG(id, "alloc FAILED: heap exhausted");
        }
    }
    void delete_obj() const {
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

    void stop_the_world() const {
        if (!ctrl.stop_requested)
        {
            return;
        }
        std::unique_lock<std::mutex> lock(ctrl.mtx);
        if (!ctrl.stop_requested)
        {
            return;
        }
        ctrl.stopped_count++;
        //所有Mutator全部停止
        if (ctrl.stopped_count == ctrl.total_mutators)
        {
            ctrl.all_stopped.notify_one();
        }
        ctrl.stw.wait(lock, [this] { return !ctrl.stop_requested; });
        ctrl.start_count++;
        //所有Mutator全部启动
        if(ctrl.start_count == ctrl.total_mutators){
            ctrl.all_start.notify_one();
        }

    }

    void run()
    {
        const std::vector<int> actions{ALLOC_OBJ,DELETE_OBJ,READ_OBJ_FIELD, READ_OBJ,WRITE_OBJ_FIELD, WRITE_OBJ, CREATE_FRAME, DELETE_FRAME};
        const std::vector<int> weights{15,10,20,15,15,15,5, 5};
        WeightRandom action_generator(actions, weights);

        MUTATOR_LOG(id, "started");
        while (true)
        {
            const int action = action_generator.next();
            if (!this->frame)
            {
                this->create_frame();
            }
            switch (action)
            {
            case ALLOC_OBJ:
                this->alloc_obj();
                break;
            case DELETE_OBJ:
                this->delete_obj();
                break;
            case READ_OBJ_FIELD:
                this->read_obj_field();
                break;
            case READ_OBJ:
                this->read_obj();
                break;
            case WRITE_OBJ:
                this->write_obj();
                break;
            case WRITE_OBJ_FIELD:
                this->write_obj_field();
                break;
            case CREATE_FRAME:
                this->create_frame();
                break;
            case DELETE_FRAME:
                this->delete_frame();
                break;
            default:
                break;
            }
            stop_the_world();
            std::this_thread::sleep_for(std::chrono::milliseconds(SLEEP_MS));
        }
    }
};

class MutatorManager
{
public:
    std::vector<Mutator> mutators;
    explicit MutatorManager(const size_t num_mutators, const std::function<Object *()> &alloc = nullptr, const std::function<void (Object **)> &read_barrier = nullptr,
                            const std::function<void(Object **, Object *)> &write_barrier = nullptr)
    {
        controller.total_mutators = num_mutators;
        mutators.reserve(num_mutators);
        for (size_t i = 0; i < num_mutators; ++i)
        {
            mutators.emplace_back(controller, i);
            mutators.back().alloc = alloc;
            mutators.back().read_barrier = read_barrier;
            mutators.back().write_barrier = write_barrier;
        }
    }

    void start()
    {
        {
            std::lock_guard<std::mutex> l(MutatorLogger::coutMtx());
            std::cout << "[MutatorManager] starting " << mutators.size() << " mutator(s)" << std::endl;
        }
        for (auto &m : mutators)
        {
            threads.emplace_back([&m] { m.run(); });
        }
    }

    void stop_the_world()
    {
        std::unique_lock lock(controller.mtx);
        {
            std::lock_guard<std::mutex> l(MutatorLogger::coutMtx());
            std::cout << "[MutatorManager] STW: pausing " << controller.total_mutators << " mutator(s)" << std::endl;
        }
        controller.stop_requested = true;
        controller.stopped_count = 0;
        controller.start_count = 0;
        controller.all_stopped.wait(lock, [this]
                                    { return controller.stopped_count == controller.total_mutators; });
        {
            std::lock_guard<std::mutex> l(MutatorLogger::coutMtx());
            std::cout << "[MutatorManager] STW: all paused" << std::endl;
        }
    }

    void resume_all()
    {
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

    void stop_all(){
        resume_all();
    }

private:
    STWController controller;
    std::vector<std::thread> threads;
};

#endif
