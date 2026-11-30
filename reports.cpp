#include "emulator.hpp"

#include <iostream>

// Placeholder hooks: replace these messages with the report and process-screen
// behavior required by the MO1/MO2 specs.
void showProcessSmi(Sim&) {
    std::cout << "process-smi is not implemented yet.\n";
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
