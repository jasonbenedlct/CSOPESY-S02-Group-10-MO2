#include "emulator.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <thread>

namespace {
static std::tm localTime(std::time_t value) {
    std::tm result{};
#if defined(_WIN32)
    localtime_s(&result, &value);
#else
    localtime_r(&value, &result);
#endif
    return result;
}

static std::string stampNow() {
    std::time_t value = std::time(nullptr);
    std::tm local = localTime(value);
    char buffer[64];
    std::strftime(buffer, sizeof buffer, "%m/%d/%Y %I:%M:%S%p", &local);
    return buffer;
}

static std::string hmsNow() {
    std::time_t value = std::time(nullptr);
    std::tm local = localTime(value);
    char buffer[32];
    std::strftime(buffer, sizeof buffer, "%H:%M:%S", &local);
    return buffer;
}
}

void Sim::initialize(const Config& config) {
    cfg = config;
    procs.clear(); order.clear(); ready.clear(); sleepers.clear();
    cores.assign(cfg.numCpu, Core());
    tick = idleTicks = activeTicks = genTicks = 0;
    nextId = autoName = 1;
    gen = false;
    quit = false;
    memory.initialize(cfg);
    initialized = true;
}

PP Sim::makeProcess(const std::string& name, u64 mem, std::vector<Ins> code) {
    auto process = std::make_shared<Process>();
    process->id = nextId++;
    process->name = name;
    process->memSize = mem;
    const u64 virtualBytes = mem + 64; // User data plus the fixed symbol-table segment.
    process->pages = static_cast<int>((virtualBytes + cfg.frameSize - 1) / cfg.frameSize);
    process->pageTable.assign(process->pages, -1);
    process->code = std::move(code);
    process->created = stampNow();
    procs[process->id] = process;
    order.push_back(process);
    ready.push_back(process);
    return process;
}

bool Sim::nameTaken(const std::string& name) const {
    for (const auto& process : order) if (process->name == name) return true;
    return false;
}

std::vector<Ins> Sim::randomCode(u64 mem, const std::string& processName) {
    u64 count = cfg.minIns + (cfg.maxIns > cfg.minIns ? rng() % (cfg.maxIns - cfg.minIns + 1) : 0);
    std::vector<Ins> code;
    code.reserve(count);
    for (u64 i = 0; i < count; ++i) {
        Ins instruction;
        int type = rng() % 7;
        std::string variable = "var" + std::to_string(rng() % 12);
        switch (type) {
            case 0:
                instruction.op = PRINT;
                instruction.parts = {{true, "Hello world from " + processName + "!"}};
                break;
            case 1:
                instruction.op = DECLARE;
                instruction.v = variable;
                instruction.x.val = rng() % 100;
                break;
            case 2:
            case 3:
                instruction.op = type == 2 ? ADD : SUB;
                instruction.v = variable;
                instruction.x.isVar = true;
                instruction.x.name = "var" + std::to_string(rng() % 12);
                instruction.y.val = rng() % 20;
                break;
            case 4:
                instruction.op = SLEEP;
                instruction.x.val = 1 + rng() % 5;
                break;
            default: {
                instruction.op = type == 5 ? READ : WRITE;
                instruction.v = variable;
                instruction.x.val = rng() % 1000;
                u64 address = (rng() % (mem / 2)) * 2;
                char text[32];
                std::snprintf(text, sizeof text, "0x%llX", static_cast<unsigned long long>(address));
                instruction.addr = address;
                instruction.addrText = text;
                break;
            }
        }
        code.push_back(std::move(instruction));
    }
    return code;
}

u64 Sim::randomMem() {
    int low = 0, high = 0;
    while ((1ULL << low) < cfg.minMemProc) ++low;
    while ((1ULL << high) < cfg.maxMemProc) ++high;
    return 1ULL << (low + rng() % (high - low + 1));
}

void Sim::generate() {
    char name[32];
    do std::snprintf(name, sizeof name, "process%02d", autoName++); while (nameTaken(name));
    u64 mem = randomMem();
    makeProcess(name, mem, randomCode(mem, name));
}

void Sim::freeProcessMemory(Process& process) { memory.freeProcessMemory(process); }

void Sim::violate(Process& process, const std::string& address) {
    process.state = VIOLATED;
    process.violTime = hmsNow();
    process.violAddr = address;
    freeProcessMemory(process);
}

uint16_t Sim::valOf(Process& process, const Operand& operand) {
    if (!operand.isVar) return operand.val;
    auto found = process.slots.find(operand.name);
    int slot;
    if (found != process.slots.end()) slot = found->second;
    else if (process.slots.size() < 32) {
        slot = static_cast<int>(process.slots.size());
        process.slots[operand.name] = slot;
    } else return 0;
    return memory.read16(process, process.memSize + static_cast<u64>(slot) * 2, procs);
}

void Sim::setVar(Process& process, const std::string& name, uint16_t value) {
    auto found = process.slots.find(name);
    int slot;
    if (found != process.slots.end()) slot = found->second;
    else if (process.slots.size() < 32) {
        slot = static_cast<int>(process.slots.size());
        process.slots[name] = slot;
    } else return;
    memory.write16(process, process.memSize + static_cast<u64>(slot) * 2, value, procs);
}

void Sim::exec(Process& process, int coreId) {
    const Ins& instruction = process.code[process.pc];
    switch (instruction.op) {
        case PRINT: {
            std::string output;
            for (const auto& part : instruction.parts) {
                if (part.first) output += part.second;
                else output += std::to_string(valOf(process, Operand{true, 0, part.second}));
            }
            process.logs.push_back("(" + stampNow() + ") Core:" + std::to_string(coreId) + " \"" + output + "\"");
            break;
        }
        case DECLARE:
            setVar(process, instruction.v, valOf(process, instruction.x));
            break;
        case ADD: {
            unsigned sum = static_cast<unsigned>(valOf(process, instruction.x)) + valOf(process, instruction.y);
            setVar(process, instruction.v, static_cast<uint16_t>(sum > 65535 ? 65535 : sum));
            break;
        }
        case SUB: {
            int left = valOf(process, instruction.x), right = valOf(process, instruction.y);
            setVar(process, instruction.v, static_cast<uint16_t>(left < right ? 0 : left - right));
            break;
        }
        case SLEEP:
            process.state = SLEEPING;
            process.wake = tick + instruction.x.val;
            sleepers.push_back(procs[process.id]);
            break;
        case READ:
            if (process.memSize < 2 || instruction.addr > process.memSize - 2) {
                violate(process, instruction.addrText);
                return;
            }
            setVar(process, instruction.v, memory.read16(process, instruction.addr, procs));
            break;
        case WRITE:
            if (process.memSize < 2 || instruction.addr > process.memSize - 2) {
                violate(process, instruction.addrText);
                return;
            }
            memory.write16(process, instruction.addr, valOf(process, instruction.x), procs);
            break;
    }
    ++process.pc;
    if (process.state == RUNNING && process.pc >= process.code.size()) {
        process.state = FINISHED;
        process.finishedAt = stampNow();
        freeProcessMemory(process);
    }
}

void Sim::step() {
    ++tick;
    for (size_t i = 0; i < sleepers.size();) {
        if (sleepers[i]->wake <= tick) {
            PP waking = sleepers[i];
            sleepers.erase(sleepers.begin() + i);
            if (waking->pc >= waking->code.size()) {
                waking->state = FINISHED;
                waking->finishedAt = stampNow();
                freeProcessMemory(*waking);
            } else {
                waking->state = READY;
                ready.push_back(waking);
            }
        } else ++i;
    }
    if (gen) {
        ++genTicks;
        if (genTicks % cfg.batchFreq == 0) generate();
    }
    for (size_t coreIndex = 0; coreIndex < cores.size(); ++coreIndex) {
        Core& core = cores[coreIndex];
        if (!core.p && !ready.empty()) {
            core.p = ready.front();
            ready.pop_front();
            core.p->state = RUNNING;
            core.p->core = static_cast<int>(coreIndex);
            core.quantumUsed = core.delay = 0;
        }
        if (!core.p) { ++idleTicks; continue; }
        ++activeTicks;
        Process& process = *core.p;
        ++core.quantumUsed;
        if (core.delay > 0) --core.delay;
        else {
            exec(process, static_cast<int>(coreIndex));
            if (process.state == RUNNING) core.delay = cfg.delays;
        }
        if (process.state != RUNNING) {
            process.core = -1;
            core.p = nullptr;
            continue;
        }
        if (cfg.sched == "rr" && core.quantumUsed >= cfg.quantum) {
            if (!ready.empty()) {
                process.state = READY;
                process.core = -1;
                ready.push_back(core.p);
                core.p = nullptr;
            } else core.quantumUsed = 0;
        }
    }
    if (tick % 5 == 0) memory.flushBacking();
}

void Sim::loop() {
    while (!quit) {
        { std::lock_guard<std::mutex> guard(m); step(); }
        std::this_thread::sleep_for(std::chrono::milliseconds(cfg.tickMs));
    }
}

