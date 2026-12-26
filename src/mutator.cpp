#include "mutator.h"

#include <iostream>

#include "heap.h"

//全局mutator
std::vector<Mutator> mutators;

int randomRange(const int n) {
    if (n <= 0) {
        throw std::invalid_argument("n must be positive integer");
    }
    static std::random_device rd;
    static std::mt19937 gen(rd());
    std::uniform_int_distribution dist(0, n - 1);
    return dist(gen);
}

Object **pickRandomField(Object *obj) {
    if (!obj) {
        return nullptr;
    }
    BaseType *type = obj->type;

    size_t index;
    if (const auto *t1 = dynamic_cast<Type *>(type)) {
        index = randomRange(t1->fields.size());
        do {
            if (t1->fields[index]->storageType == POINTER) {
                break;
            }
            index = (index + 1) % t1->fields.size();
        } while (true);
        return fieldAddress(obj, index);
    }

    if (const auto *t2 = dynamic_cast<ArrayType *>(type)) {
        if (t2->elementType != OBJECT || t2->elementStorageType != POINTER) {
            return nullptr;
        }
        index = randomRange(t2->length);
        return itemAddress(obj, index);
    }
    return nullptr;
}


Mutator::Mutator(STWController &ctrl, const size_t id)
    : id(id), ctrl(ctrl) {
    stack.reserve(INIT_STACK);
}

void Mutator::setManager(MutatorManager *m) {
    this->manager = m;
}


void Mutator::readObjField()  {
    if (stack.empty() || !readBarrier) {
        return;
    }
    if (stack.empty()) {
        return;
    }
    const int pick = randomRange(stack.size());
    Object *obj = clearMark(stack[pick]);

    if (!obj) {
        return;
    }

    Object **ref = pickRandomField(obj);
    if (!ref) {
        return;
    }
#ifdef MUTATOR_LOG_VERBOSE
    MUTATOR_LOG(id, "read stack[" << pick << "] obj field");
#endif
    if (stack.empty()) {
        return;
    }
    stack[randomRange(stack.size())] = readBarrier(ref);
}

void Mutator::writeObj()  {
    if (stack.empty()) {
        return;
    }
    const int src = randomRange(stack.size());
    Object * &obj = stack[src];
    if (!obj) {
        return;
    }
#ifdef MUTATOR_LOG_VERBOSE
    MUTATOR_LOG(id, "write obj [" << src << "]");
#endif
    obj = callAlloc();
}

void Mutator::writeObjField()  {
    if (stack.empty()) {
        return;
    }
    const int src = randomRange(stack.size());
    Object *obj = clearMark(stack[src]);
    if (!obj) {
        return;
    }
    Object **ref = pickRandomField(obj);
    Object *dst = mutators[randomRange(mutators.size())].randomAliveObj();
#ifdef MUTATOR_LOG_VERBOSE
    MUTATOR_LOG(id, "write field [" << src << "] dst=" << dst);
#endif
    writeBarrier(obj, ref, dst);
}

void Mutator::addObj(Object *obj) {
    stack.push_back(obj);
}

void Mutator::allocObj() {
    Object *obj = callAlloc();
    addObj(obj);
#ifdef MUTATOR_LOG_VERBOSE
    MUTATOR_LOG(id, "alloc " << (obj->type ? obj->type->name : "?")
                << " (stack.size=" << this->frame->stack.size() << ")");
#endif
}

void Mutator::deleteObj()  {
    if (stack.empty()) {
        return;
    }
    const int pick = randomRange(stack.size());
#ifdef MUTATOR_LOG_VERBOSE
    MUTATOR_LOG(id, "delete obj[" << pick << "/" << frame->stack.size() << "]");
#endif
    stack[pick] = nullptr;
}

void Mutator::stopTheWorld() const {
    if (!ctrl.stopRequested) {
        return;
    }
    std::unique_lock<std::mutex> lock(ctrl.stwMtx);
    ctrl.stoppedCount.fetch_add(1);
    if (ctrl.stoppedCount == ctrl.activeMutators) {
        ctrl.allStopped.notify_one();
    }
    ctrl.stw.wait(lock, [this] { return !ctrl.stopRequested; });
    ctrl.startCount.fetch_add(1);
    if (ctrl.startCount == ctrl.activeMutators) {
        ctrl.allStart.notify_one();
    }
}

Object *Mutator::randomAliveObj() const {
    if (stack.empty()) {
        return nullptr;
    }
    if (stack.size() == 0) {
        throw std::runtime_error("randomAliveObj: stack empty");
    }
    const int pick = randomRange(stack.size());
    Object *obj = clearMark(stack[pick]);
    if (!obj) {
        return nullptr;
    }
    Object **ref = pickRandomField(obj);
    return readBarrier(ref);
}

Object *Mutator::callAlloc() const {
    Object *obj = alloc();
    if (obj == nullptr) {
        //尝试进行gc
        manager->collect();
        obj = alloc();
        if (obj == nullptr) {
            throw std::runtime_error("Out of memory");
        }
    }
    return obj;
}

void Mutator::run() {
    const std::vector<int> actions{
        ALLOC_OBJ, DELETE_OBJ, READ_OBJ_FIELD, WRITE_OBJ_FIELD, WRITE_OBJ,
    };
    const std::vector weights{15, 10, 20, 20, 15};
    WeightRandom actionGenerator(actions, weights);

    MUTATOR_LOG(id, "started");
    while (!exit) {
        const int action = actionGenerator.next();
        switch (action) {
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
            default:
                break;
        }
        stopTheWorld();
        std::this_thread::sleep_for(std::chrono::milliseconds(SLEEP_MS));
    }

    MUTATOR_LOG(id, "exit");
}


MutatorManager::MutatorManager(const size_t numMutators, Heap *heap,
                               const std::function<Object *()> &alloc) : heap(heap) {
    controller.activeMutators = numMutators;
    mutators.clear();
    mutators.reserve(numMutators);
    for (size_t i = 0; i < numMutators; ++i) {
        mutators.emplace_back(controller, i);
        mutators.back().alloc = alloc;
        mutators.back().readBarrier = heap->getReadBarrier();
        mutators.back().writeBarrier = heap->getWriteBarrier();
    }
}

void MutatorManager::start() {
    {
        std::lock_guard l(MutatorLogger::coutMtx());
        std::cout << "[MutatorManager] starting " << mutators.size() << " mutator(s)" << std::endl;
    }
    for (auto &m: mutators) {
        m.setManager(this);
        threads.emplace_back([&m] { m.run(); });
    }
}

void MutatorManager::stopTheWorld() {
    if (exit) {
        return;
    }
    std::unique_lock lock(controller.stwMtx);
    {
        std::lock_guard<std::mutex> l(MutatorLogger::coutMtx());
        std::cout << "[MutatorManager] STW: pausing " << controller.activeMutators << " mutator(s)" << std::endl;
    }

    controller.stopRequested = true;
    controller.stoppedCount = 0;
    controller.startCount = 0;
    controller.allStopped.wait(lock, [this] { return controller.stoppedCount == controller.activeMutators; });
    {
        std::lock_guard l(MutatorLogger::coutMtx());
        std::cout << "[MutatorManager] STW: all paused" << std::endl;
    }

}

void MutatorManager::resumeAll() {
    if (exit) {
        return;
    }
    std::unique_lock lock(controller.stwMtx);
    controller.stopRequested = false;
    controller.stw.notify_all();
    controller.allStart.wait(lock, [this] { return controller.startCount == controller.activeMutators; });
    {
        std::lock_guard<std::mutex> l(MutatorLogger::coutMtx());
        std::cout << "[MutatorManager] STW: resuming all mutator(s)" << std::endl;
    }
}

void MutatorManager::stopAll() {
    for (auto &m: mutators) {
        m.exit = true;
    }
    for (auto &t: threads) {
        t.join();
    }
    threads.clear();
    exit = true;
}

void MutatorManager::collect() {
    const bool isMutator = currentThreadIsMutator();

    if (isMutator) {
        //更改活跃Mutator数量,这样stw时，就会忽略当前线程
        controller.activeMutators.fetch_sub(1);
    }

    //成功设置gc状态
    if (bool expect = false; controller.executeGc.compare_exchange_strong(expect, true, std::memory_order_acquire)) {
        heap->collect(*this);
        controller.executeGc.store(false, std::memory_order_release);
        controller.gcWait.notify_all();
    } else {
        //已经在执行gc,等待gc执行完成
        std::unique_lock lock(controller.gcMtx);
        if (isMutator && controller.stoppedCount == controller.activeMutators) {
            controller.allStopped.notify_one();
        }
        controller.gcWait.wait(lock, [this] { return this->controller.executeGc == false; });
    }

    if (isMutator) {
        //本轮gc执行结束，设置当前Mutator活跃
        controller.activeMutators.fetch_add(1);
    }
}

MutatorManager::~MutatorManager() {
    stopAll();
}

bool MutatorManager::currentThreadIsMutator() const {
    for (auto &th: threads) {
        if (std::this_thread::get_id() == th.get_id()) {
            return true;
        }
    }
    return false;
}
