# Single-threaded C/C++ Debugger with Command-line Visulisations for Linux

## Instructions for use:
1. ### Build the Debugger:  
from top level directory... [/mm1053/]
```bash
make build 
```
### 2. Run against a compiled target binary/program:
```bash
./Src/debugger ./Test/<target_name>
```

This single-steps through the target and prints the instruction pointer at each step (RIP on x86_64, PC on ARM_64).

### 3. Run with a softwre breakpoint [static binaries]! 

First, find desired ADDRESS via `readelf -s ./path/<target_static_name> | grep -w main`.

```bash
1. readelf -s ./path/<target_static_name> | grep -w main # If address is 0000000000401725, copy 401725.

# Then plug the address into the debugger call: 
2. ./Src/debugger ./Test/<static_target_name> 0xADDRESS # E.g. 0x401725
```

### General Make Commands:
- `make` - build the debugger.
- `make tests` - build test binaries.
- `make build` - build everything (debugger+tests).
- `make clean` - rmove binaries.

## Project Structure
- `Src/core.c` - Core debugger component.
- `Test/` - Test programs for debugging examples and developoment of debugger.
- `Makefile` - Build automation

----
This is the repository that you are going to use **individually** for developing your project. Please use the resources provided in the module to learn about **plagiarism** and how plagiarism awareness can foster your learning.

Regarding the use of this repository, once a feature (or part of it) is developed and **working** or parts of your system are integrated and **working**, define a commit and push it to the remote repository. You may find yourself making a commit after a productive hour of work (or even after 20 minutes!), for example. Choose commit message wisely and be concise.

Please choose the structure of the contents of this repository that suits the needs of your project but do indicate in this file where the main software artefacts are located.
