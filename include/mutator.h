
#ifndef GC_MUTATOR_H
#define GC_MUTATOR_H

#include "type.h"
#include "object.h"
#include <vector>
#include <cassert>
#include <iostream>
#include <random>
#include <iomanip>
#include <thread>
#include <chrono>
#include <functional>
#include <mutex>
#include <condition_variable>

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
        // 计算前缀和
        for (int w : weights)
        {
            sum += w;
            prefixSum.push_back(sum);
        }
        // 随机种子：用随机设备初始化，避免固定序列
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

// 当Frame中对象数量大于MAX_FRAME_SIZE时，应该重新创建一个Frame，避免对象stack元素地址发生变化
#define MAX_FRAME_SIZE 20

struct Frame
{
    Frame *prev = nullptr;
    Frame *next = nullptr;
    std::vector<Object *> stack;

    Frame(Frame *prev) : prev(prev)
    {
        stack.reserve(MAX_FRAME_SIZE);
    }
};

namespace
{
    enum Mutator_Action
    {
        ALLOC_OBJ,
        READ_OBJ,
        WRITE_OBJ,
        CREATE_FRAME,
        DELETE_FRAME,
    };
};

// 用于停止所有的Mutator
struct STWController
{
    std::mutex mtx;
    std::condition_variable stw;
    std::condition_variable all_stopped;

    bool stop_requested = false;
    size_t stopped_count = 0;
    size_t total_mutators = 0;
};

#define SLEEP_MS 100

struct Mutator
{
public:
    Frame *frame = nullptr;
    STWController &ctrl;
    Mutator(STWController &ctrl) : ctrl(ctrl)
    {
    }

    std::function<Object *()> alloc = nullptr;
    // xxx =src
    std::function<void(Object *)> read_barrier = nullptr;
    // src[index] = field
    std::function<void(Object *, size_t, Object *)> write_barrier = nullptr;

    void create_frame()
    {
        if (frame && frame->stack.size() < MAX_FRAME_SIZE / 2)
        {
            std::cout << "create frame fail" << std::endl;
            return;
        }
        std::cout << "create frame" << std::endl;
        Frame *new_f = new Frame(frame);
        if(frame){
            frame->next = new_f;
        }
        frame = new_f;
    }

    void delete_frame()
    {
        if (frame && frame->stack.size() < MAX_FRAME_SIZE / 2)
        {
            std::cout << "delete frame fail" << std::endl;
            return;
        }
        std::cout << "delete frame" << std::endl;
        Frame *delete_f = frame;
        if(frame->prev){
            frame->prev->next = nullptr;
        }
        frame = frame->prev;
        delete delete_f;
    }
    void read_frame()
    {
        if (!frame || frame->stack.empty() || !read_barrier)
        {
            return;
        }
        // 随机的选择一个
        std::cout << frame->stack.size();
        int pick = randomRange(frame->stack.size());
        read_barrier(frame->stack[pick]);
    }
    void write_frame()
    {
        if (!frame || frame->stack.empty())
        {
            return;
        }
        // 这里写入的都是指针类型
        // 要更新的对象
        std::cout << frame->stack.size() << std::endl;
        int src = randomRange(frame->stack.size());
        int index;
        BaseType *type = frame->stack[src]->type;
        if (auto *t1 = dynamic_cast<Type *>(type))
        {
            std::cout << t1->fields.size() << std::endl;
            index = randomRange(t1->fields.size());
            do
            {
                if (t1->fields[index]->storageType == POINTER)
                {
                    break;
                }
                index = (index + 1) % t1->fields.size();
            } while (true);
        }
        else if (auto *t2 = dynamic_cast<ArrayType *>(type))
        {
            index = randomRange(t2->length);
        }
        // 写入内容
        int dst = randomRange(frame->stack.size());
        write_barrier(frame->stack[src], index, frame->stack[dst]);
    }

    void alloc_obj()
    {
        if (!frame)
        {
            this->create_frame();
        }
        if (frame->stack.size() == frame->stack.capacity())
        {
            this->create_frame();
        }
        this->frame->stack.push_back(alloc());
    }

    void stop_the_world()
    {

        std::unique_lock<std::mutex> lock(ctrl.mtx);

        if (!ctrl.stop_requested)
        {
            return;
        }

        ctrl.stopped_count++;

        // 全部mutator都停止下来了，通知控制线程
        if (ctrl.stopped_count == ctrl.total_mutators)
        {
            ctrl.all_stopped.notify_one();
        }

        // 等待唤醒
        ctrl.stw.wait(lock, [this]
                      { return !ctrl.stop_requested; });
    }

    void run()
    {

        const std::vector<int> actions{ALLOC_OBJ, READ_OBJ, WRITE_OBJ, CREATE_FRAME, DELETE_FRAME};
        // 设置不同行为的权重
        const std::vector<int> weights{20, 35, 35, 5, 5};

        WeightRandom action_generator(actions, weights);

        while (true)
        {
            int action = action_generator.next();

            std::cout << "run!!!!" << std::endl;
            if (!this->frame)
            {
                std::cout << "createcreate" << std::endl;
                this->create_frame();
            }

            switch (action)
            {
            case ALLOC_OBJ:
                this->alloc_obj();
                break;
            case READ_OBJ:
                this->read_frame();
                break;
            case WRITE_OBJ:
                this->write_frame();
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
    explicit MutatorManager(size_t num_mutators, std::function<Object *()> alloc = nullptr, std::function<void(Object *)> read_barrier = nullptr,
                            std::function<void(Object *, size_t, Object *)> write_barrier = nullptr)
        : controller{}
    {
        controller.total_mutators = num_mutators;

        for (size_t i = 0; i < num_mutators; ++i)
        {
            Mutator m(controller);
            m.alloc = alloc;
            m.read_barrier = read_barrier;
            m.write_barrier = write_barrier;
            mutators.push_back(std::move(m));
        }
    }

    void start()
    {
        for (auto &m : mutators)
        {
            threads.emplace_back([&m]
                                 { m.run(); });
        }
    }

    void stop_the_world()
    {
        std::unique_lock<std::mutex> lock(controller.mtx);

        // 1. 发起 STW
        controller.stop_requested = true;
        controller.stopped_count = 0;

        // 2. 等待所有 Mutator 停下
        controller.all_stopped.wait(lock, [this]
                                    { return controller.stopped_count == controller.total_mutators; });
    }
    void resume_all()
    {
        std::unique_lock<std::mutex> lock(controller.mtx);
        controller.stop_requested = false;
        controller.stw.notify_all();
    }
    void stop_all(){
        resume_all();
    }

private:
    STWController controller;
    std::vector<Mutator> mutators;
    std::vector<std::thread> threads;
};

#endif
