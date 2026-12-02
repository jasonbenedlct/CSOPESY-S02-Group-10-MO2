#include "emulator.hpp"

#include <iostream>
#include <sstream>

namespace {
Sim S;

std::string trim(const std::string& value) {
    size_t first = value.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    size_t last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

void banner() {
    std::cout << "CSOPESY command-line emulator\n"
                 "Type 'initialize' to begin, 'exit' to quit.\n";
}
}

void clearScreen() {
#ifdef _WIN32
    std::system("cls");
#else
    std::cout << "\033[2J\033[H" << std::flush;
#endif
}

int runCli() {
    banner();
    std::string line;
    while (true) {
        std::cout << "root:\\> " << std::flush;
        if (!std::getline(std::cin, line)) break;
        line = trim(line);
        if (line.empty()) continue;
        std::istringstream commandLine(line);
        std::string command;
        commandLine >> command;

        if (S.currentScreen == MainMenu) {
            if (command == "exit") break;
            if (command == "clear" || command == "cls") { std::cout << "\033[2J\033[H"; banner(); continue; }
            if (command == "initialize") {
                if (S.initialized) { std::cout << "Already initialized.\n"; continue; }
                Config config;
                std::string error;
                if (!loadConfig("config.txt", config, error)) {
                    std::cout << "Initialization failed: " << error << '\n';
                    continue;
                }
                {
                    std::lock_guard<std::mutex> guard(S.m);
                    S.initialize(config);
                    S.th = std::thread([] { S.loop(); });
                }
                std::cout << "Initialized: " << S.cfg.numCpu << " CPU(s), scheduler=" << S.cfg.sched
                          << ", memory=" << S.cfg.maxMem << "B, frame=" << S.cfg.frameSize
                          << "B (" << S.memory.frameCount() << " frames)\n";
                continue;
            }
            if (!S.initialized) {
                std::cout << "Please run 'initialize' first.\n";
                continue;
            }

            if (command == "scheduler-start" || command == "scheduler-test") {
                std::lock_guard<std::mutex> guard(S.m);
                if (S.gen) std::cout << "Scheduler is already generating processes.\n";
                else { S.gen = true; std::cout << "Scheduler started.\n"; }
            } else if (command == "scheduler-stop") {
                std::lock_guard<std::mutex> guard(S.m);
                if (!S.gen) std::cout << "Scheduler is not generating processes.\n";
                else { S.gen = false; std::cout << "Scheduler stopped.\n"; }
            } else if (command == "process-smi") {
                showProcessSmi(S);
            } else if (command == "vmstat") {
                showVmstat(S);
            } else if (command == "report-util") {
                showUtilReport(S, true);
            } else if (command == "screen") {
                std::string option;
                commandLine >> option;
                if (option == "-ls") {
                    showUtilReport(S, false);
                } else if (option == "-s") {
                    std::string name, memoryText, extra;
                    commandLine >> name >> memoryText >> extra;
                    if (name.empty() || memoryText.empty() || !extra.empty() || !validName(name)) {
                        std::cout << "Usage: screen -s <process_name> <process_memory_size>\n";
                        continue;
                    }
                    u64 memorySize;
                    if (!parseMemorySize(memoryText, memorySize)) {
                        std::cout << "invalid memory allocation\n";
                        continue;
                    }
                    PP process;
                    {
                        std::lock_guard<std::mutex> guard(S.m);
                        if (S.nameTaken(name)) { std::cout << "Process " << name << " already exists.\n"; continue; }
                        process = S.makeProcess(name, memorySize, S.randomCode(memorySize, name));
                    }
                    S.currentScreen = ProcessMenu;
                    clearScreen();
                    S.currentProcess = process;
                    showProcessScreen(S, process);
                } else if (option == "-c") {
                    std::string name, memoryText;
                    commandLine >> name >> memoryText;
                    std::string rest;
                    std::getline(commandLine, rest);
                    rest = trim(rest);
                    if (name.empty() || memoryText.empty() || !validName(name) || rest.size() < 2 ||
                        rest.front() != '"' || rest.back() != '"') {
                        std::cout << "invalid command\n";
                        continue;
                    }
                    u64 memorySize;
                    if (!parseMemorySize(memoryText, memorySize)) {
                        std::cout << "invalid memory allocation\n";
                        continue;
                    }
                    std::string body = rest.substr(1, rest.size() - 2);
                    for (size_t i; (i = body.find("\\\"")) != std::string::npos;) body.replace(i, 2, "\"");
                    std::vector<Ins> code;
                    if (!parseInstructionList(body, code)) {
                        std::cout << "invalid command\n";
                        continue;
                    }
                    PP process;
                    {
                        std::lock_guard<std::mutex> guard(S.m);
                        if (S.nameTaken(name)) { std::cout << "Process " << name << " already exists.\n"; continue; }
                        process = S.makeProcess(name, memorySize, std::move(code));
                    }
                    showProcessScreen(S, process);
                } else if (option == "-r") {
                    std::string name;
                    commandLine >> name;
                    PP process;
                    {
                        std::lock_guard<std::mutex> guard(S.m);
                        for (const auto& candidate : S.order)
                            if (candidate->name == name && candidate->state != FINISHED) process = candidate;
                    }
                    if (process) showProcessScreen(S, process);
                    else std::cout << "Process " << name << " not found.\n";
                } else {
                    std::cout << "Usage: screen -s <name> <mem> | screen -c <name> <mem> \"<instructions>\" | screen -r <name> | screen -ls\n";
                }
            } else {
                std::cout << "Unrecognized command: " << command << '\n';
            }
        } else if (S.currentScreen == ProcessMenu) {
            if (command == "exit") {
                S.currentScreen = MainMenu;
            } else if (command == "process-smi") {
                showProcessScreen(S, S.currentProcess);
            } else {
                std::cout << "Unrecognized command: " << command << '\n';
            }
        }
    }

    if (S.initialized) {
        S.quit = true;
        if (S.th.joinable()) S.th.join();
        std::lock_guard<std::mutex> guard(S.m);
        S.memory.flushBacking();
    }
    return 0;
}
