# CSOPESY MO2 Multitasking OS Emulator

Group: CSOPESY S02 Group 10

Members:

1. Adriano, Mark Luis
2. Buenavente, Djuvalle Antoiney
3. Lee, Jason Benedict
4. Perez, Jose Bryan

## Build

From this directory, compile with a C++17 compiler and pthread support:

```sh
g++ -O2 -std=c++17 -pthread main.cpp cli.cpp simulator.cpp memory_manager.cpp instruction_parser.cpp config.cpp reports.cpp -o csopesy
```

## Run

Run the executable from this directory so it can read `config.txt`:

```sh
./csopesy
```

In Windows PowerShell, use `.\csopesy.exe`.

At the prompt, enter `initialize` before using the other emulator commands. The emulator writes `csopesy-log.txt` and `csopesy-backing-store.txt` in the current working directory.

## Code layout

- `main.cpp` starts the application.
- `cli.cpp` handles command input and dispatch.
- `emulator.hpp` defines shared types and interfaces.
- `config.cpp` loads and validates `config.txt`.
- `instruction_parser.cpp` parses process instructions.
- `memory_manager.cpp` manages frames, paging, and the backing store.
- `simulator.cpp` manages processes, scheduling, and instruction execution.
- `reports.cpp` provides process and memory reporting commands.

