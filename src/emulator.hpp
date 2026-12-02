#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <random>
#include <string>
#include <thread>
#include <utility>
#include <vector>

using u64 = uint64_t;

struct Config {
    int numCpu = 1;
    std::string sched = "fcfs";
    u64 quantum = 1, batchFreq = 1, minIns = 1, maxIns = 1, delays = 0;
    u64 maxMem = 0, frameSize = 0, minMemProc = 0, maxMemProc = 0;
    int tickMs = 10;
};

enum Op { PRINT, DECLARE, ADD, SUB, SLEEP, READ, WRITE };
struct Operand { bool isVar = false; uint16_t val = 0; std::string name; };
struct Ins {
    Op op = PRINT;
    std::string v;
    Operand x, y;
    std::vector<std::pair<bool, std::string>> parts;
    u64 addr = 0;
    std::string addrText;
};

enum PState { READY, RUNNING, SLEEPING, FINISHED, VIOLATED };
struct Process {
    int id = 0;
    std::string name;
    u64 memSize = 0;
    int pages = 0;
    std::vector<Ins> code;
    size_t pc = 0;
    PState state = READY;
    int core = -1;
    std::map<std::string, int> slots;
    std::vector<int> pageTable;
    std::vector<std::string> logs;
    std::string created, finishedAt, violTime, violAddr;
    u64 wake = 0;
};

using PP = std::shared_ptr<Process>;
struct Frame { int pid = -1, page = -1; u64 lastUse = 0; std::vector<uint8_t> data; };
struct Core { PP p; u64 quantumUsed = 0, delay = 0; };

class MemoryManager {
public:
    void initialize(const Config& config);
    int ensurePage(Process& process, int page, const std::map<int, PP>& processes);
    uint8_t readByte(Process& process, u64 address, const std::map<int, PP>& processes);
    void writeByte(Process& process, u64 address, uint8_t value, const std::map<int, PP>& processes);
    uint16_t read16(Process& process, u64 address, const std::map<int, PP>& processes);
    void write16(Process& process, u64 address, uint16_t value, const std::map<int, PP>& processes);
    void freeProcessMemory(Process& process);
    u64 residentBytes(const Process& process) const;
    u64 usedBytes() const;
    u64 frameSize() const { return frameSize_; }
    size_t frameCount() const { return frames_.size(); }
    size_t backingPageCount() const { return backing_.size(); }
    u64 pagedIn() const { return pagedIn_; }
    u64 pagedOut() const { return pagedOut_; }
    void flushBacking();

private:
    u64 frameSize_ = 0;
    std::vector<Frame> frames_;
    std::map<std::pair<int, int>, std::vector<uint8_t>> backing_;
    u64 pagedIn_ = 0, pagedOut_ = 0, useClock_ = 0;
    bool backingDirty_ = false;
    bool readBackingPage(const std::pair<int, int>& key, std::vector<uint8_t>& data) const;
};

enum Screen {MainMenu, ProcessMenu};
class Sim {
public:
    Config cfg;
    Screen currentScreen = MainMenu;
    PP currentProcess;
    bool initialized = false;
    std::mutex m;
    MemoryManager memory;
    std::map<int, PP> procs;
    std::vector<PP> order;
    std::deque<PP> ready;
    std::vector<PP> sleepers;
    std::vector<Core> cores;
    u64 tick = 0, idleTicks = 0, activeTicks = 0, genTicks = 0;
    bool gen = false;
    int nextId = 1, autoName = 1;
    std::atomic<bool> quit{false};
    std::thread th;
    std::mt19937_64 rng{std::random_device{}()};

    void initialize(const Config& config);
    PP makeProcess(const std::string& name, u64 mem, std::vector<Ins> code);
    bool nameTaken(const std::string& name) const;
    std::vector<Ins> randomCode(u64 mem, const std::string& processName);
    void step();
    void loop();
private:
    u64 randomMem();
    void generate();
    void freeProcessMemory(Process& process);
    void violate(Process& process, const std::string& address);
    uint16_t valOf(Process& process, const Operand& operand);
    void setVar(Process& process, const std::string& name, uint16_t value);
    void exec(Process& process, int coreId);
};

bool parseInstructionList(const std::string& source, std::vector<Ins>& instructions);
bool parseMemorySize(const std::string& source, u64& memorySize);
bool loadConfig(const std::string& path, Config& config, std::string& error);
bool validName(const std::string& name);
int runCli();

// placeholders
void showProcessSmi(Sim& sim);
void showVmstat(Sim& sim);
void showUtilReport(Sim& sim, bool saveToFile);
void showProcessScreen(Sim& sim, const PP& process);
