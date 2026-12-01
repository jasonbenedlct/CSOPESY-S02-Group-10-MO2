#include "emulator.hpp"

#include <iostream>

// Placeholder hooks: replace these messages with the report and process-screen
// behavior required by the MO1/MO2 specs.
void showProcessSmi(Sim& sim) {
    int inUseCount = 0;
    for (const Core& c: sim.cores)
        if (c.p)
            inUseCount++;
    
    int cpuUtil = std::round(100.0 * inUseCount / sim.cfg.numCpu);
    u64 used = sim.memory.usedBytes();
    u64 maxMem = sim.cfg.maxMem;
    int memUtil = std::round(100.0 * used / maxMem);

    std::cout << "\n";
    std::cout << "--------------------------------------------\n";
    std::cout << "| PROCESS-SMI V01.00 Driver Version: 01.00 |\n";
    std::cout << "--------------------------------------------\n";
    std::cout << "CPU-Util: " << cpuUtil << "%\n";
    std::cout << "Memory Usage: " << used << "B / " << maxMem << "B\n";
    std::cout << "Memory Util: " << memUtil << "%\n\n";
    std::cout << "============================================\n";
    std::cout << "Running processes and memory usage:\n";
    std::cout << "--------------------------------------------\n";

    //std::cout << "process 05 134MiB\n";
    for (PP& p : sim.order) {
        if (p->state == RUNNING) {
            std::cout << p->name << " " << sim.memory.residentBytes(*p) << "B\n";
        }
    }
    
    std::cout << "--------------------------------------------\n";
}

void showVmstat(Sim&) {
    std::cout << "vmstat is not implemented yet.\n";
}

void showUtilReport(Sim&, bool saveToFile) {
    std::cout << (saveToFile ? "report-util" : "screen -ls") << " is not implemented yet.\n";
}

void showProcessScreen(Sim&, const PP& process) {
    if (process) std::cout << "Process screen for " << process->name << " is not implemented yet.\n";
}
