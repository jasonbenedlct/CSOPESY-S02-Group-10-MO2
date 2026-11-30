#include "emulator.hpp"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <map>

namespace {
bool isPowerOfTwo(u64 value) { return value && !(value & (value - 1)); }
}

bool loadConfig(const std::string& path, Config& config, std::string& error) {
    std::ifstream file(path);
    if (!file) { error = path + " not found."; return false; }

    std::map<std::string, std::string> values;
    std::string key, value;
    while (file >> key >> value) {
        value.erase(std::remove(value.begin(), value.end(), '"'), value.end());
        values[key] = value;
    }

    auto number = [&](const std::string& name, u64 low, u64 high, u64& result) {
        if (!values.count(name)) { error = "Missing parameter: " + name; return false; }
        char* end;
        errno = 0;
        u64 parsed = std::strtoull(values[name].c_str(), &end, 10);
        if (*end || values[name].empty() || errno || parsed < low || parsed > high) {
            error = "Invalid value for " + name + " (expected " + std::to_string(low) + " to " + std::to_string(high) + ").";
            return false;
        }
        result = parsed;
        return true;
    };

    Config loaded;
    u64 cpus;
    if (!number("num-cpu", 1, 128, cpus)) return false;
    loaded.numCpu = static_cast<int>(cpus);
    if (!values.count("scheduler") || (values["scheduler"] != "fcfs" && values["scheduler"] != "rr")) {
        error = "Invalid value for scheduler (fcfs or rr).";
        return false;
    }
    loaded.sched = values["scheduler"];
    const u64 maximum = 4294967296ULL;
    if (!number("quantum-cycles", 1, maximum, loaded.quantum) ||
        !number("batch-process-freq", 1, maximum, loaded.batchFreq) ||
        !number("min-ins", 1, maximum, loaded.minIns) ||
        !number("max-ins", 1, maximum, loaded.maxIns) ||
        !number("delays-per-exec", 0, maximum, loaded.delays) ||
        !number("max-overall-mem", 64, 65536, loaded.maxMem) ||
        !number("mem-per-frame", 64, 65536, loaded.frameSize) ||
        !number("min-mem-per-proc", 64, 65536, loaded.minMemProc) ||
        !number("max-mem-per-proc", 64, 65536, loaded.maxMemProc)) return false;
    if (loaded.minIns > loaded.maxIns) { error = "min-ins must be <= max-ins."; return false; }
    if (loaded.minMemProc > loaded.maxMemProc) { error = "min-mem-per-proc must be <= max-mem-per-proc."; return false; }
    for (u64 memory : {loaded.maxMem, loaded.frameSize, loaded.minMemProc, loaded.maxMemProc}) {
        if (!isPowerOfTwo(memory)) { error = "Memory parameters must be powers of 2 within [2^6, 2^16]."; return false; }
    }
    if (loaded.frameSize > loaded.maxMem) { error = "mem-per-frame cannot exceed max-overall-mem."; return false; }
    if (values.count("tick-ms")) loaded.tickMs = std::max(0, std::atoi(values["tick-ms"].c_str()));
    config = loaded;
    return true;
}
