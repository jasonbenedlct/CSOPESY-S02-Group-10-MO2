#include "emulator.hpp"

#include <iostream>
#include <sstream>
#include <iomanip>
#include <fstream>
#include <filesystem>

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

void showVmstat(Sim& sim) {
    u64 maxMem = sim.cfg.maxMem;
    u64 used = sim.memory.usedBytes();
    u64 idleTicks = sim.idleTicks;
    u64 activeTicks = sim.activeTicks;
    u64 numPagedIn = sim.memory.pagedIn();
    u64 numPagedOut = sim.memory.pagedOut();

    std::cout << "      Total memory " << maxMem << "B\n";
    std::cout << "       Used memory " << used << "B\n";
    std::cout << "       Free memory " << (maxMem - used) << "B\n";
    std::cout << "    Idle cpu ticks " << idleTicks << "\n";
    std::cout << "  Active cpu ticks " << activeTicks << "\n";
    std::cout << "   Total cpu ticks " << (idleTicks + activeTicks) << "\n";
    std::cout << "      Num paged in " << numPagedIn << "\n";
    std::cout << "     Num paged out " << numPagedOut << "\n";
}

void showUtilReport(Sim& sim, bool saveToFile) {
    const char* rule = "--------------------------------------";

    int inUseCount = 0;
    for (const Core& c: sim.cores)
        if (c.p)
            inUseCount++;

    int cpuUtil = std::round(100.0 * inUseCount / sim.cfg.numCpu);
    int numCores = sim.cores.size();

    std::ostringstream out;
    out << "CPU utilization: " << cpuUtil << "%\n";
    out << "Cores used: " << inUseCount << "\n";
    out << "Cores available: " << (numCores - inUseCount) << "\n\n";
    out << rule << "\n";

    out << "Running processes:\n";
    for (const Core& c : sim.cores) {
        if (!c.p) continue;

        const PP& p = c.p;
        int totalInstructions = p->code.size();
        int currentLine = std::min((int) p->pc + 1, totalInstructions);

        // util::formatTime(p.startTime)
        out << std::left << std::setw(12) << p->name << " (" << p->created << ")    Core: "
            << std::setw(6) << p->id << currentLine << " / " << totalInstructions << "\n";
    }

    out << "\nFinished processes:\n";
    for (const PP& p : sim.order) {
        if (p->state != FINISHED) continue;

        int totalInstructions = p->code.size();
        int currentLine = std::min((int) p->pc + 1, totalInstructions);

        // util::formatTime(p->startTime)
        out << std::left << std::setw(12) << p->name << " (" << p->created
            << ")    Finished     " << currentLine << " / " << totalInstructions << "\n";
    }
    out << rule << "\n";

    if (saveToFile) {
        const std::string path = "csopesy-log.txt";
        std::ofstream file(path);
        if (!file) {
            std::cout << "Could not write " << path << ".\n";
            return;
        }
        file << out.str();
        file.close();
        std::cout << "Report generated at " << std::filesystem::absolute(path).string() << "!\n";
    } else {
        std::cout << out.str();
    }
}

void showProcessScreen(Sim& sim, const PP& process) {
    std::ostringstream out;

    out << "Process name: " << process->name << "\n";
    out << "ID: " << process->id << "\n";
    out << "Logs:\n";

    for (const std::string logEntry : process->logs) {
        /*
        std::tm* localtime = std::localtime(&logEntry.when);
        char denormalizedTime[50];
        std::strftime(denormalizedTime, sizeof(denormalizedTime), "%m/%d/%Y %I:%M:%S%p", localtime);
        
        out << "(" << denormalizedTime << ") Core:" << logEntry.core << " ";
        if (logEntry.textId == 0) out << "\"Hello world from " << process->name << "!\"";
        else out << Symbols::instance().text(logEntry.textId);
        if (logEntry.hasValue) out << logEntry.value;
        */
        out << logEntry << "\n";
    }

    out << "\n";
    if (process->state == FINISHED) {
        out << "Finished!\n";
    } else {
        int totalInstructions = process->code.size();
        int currentLine = std::min((int) process->pc + 1, totalInstructions);

        out << "Current instruction line: " << currentLine << "\n";
        out << "Lines of code: " << totalInstructions << "\n";
    }
    out << "\n";

    std::cout << out.str();
}
