# DeepDig - Single-threaded C/C++ Debugger with Command-line Visulisations for Linux

## Build  
from top level directory`/mm1053/`
```bash
make build # This builds the debugger and test binaries.
```

Alternatively....
```bash
make tests #  Builds tests only.
make # build debugger only.
```
## Usage

### Launch against a target binary
```bash
./Src/debugger ./Test/<target_name>
```
### Launch with an initial breakpoint address
```
./Src/debugger ./Test/<target_bin> 0x[ADDRESS]
```
### CLI Commands

| Command | Short | Description |
| :-------- | :-------- | :-------- |
| dig | d | Step-into: single-step one instruction |
| go | g | Step-over: skip CALL instructions |
| run | r | Continue execution until next breakpoint |
| halt <addr> | h <addr> | Set software breakpoint at hex address |
| delete <n> | del <n> | Remove breakpoint at index n |
| info | i | List all active breakpoints |
| exit | e | Terminate debugger |

### Finding function addresses (until symbol resolution is merged)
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
- `Src/control.cpp` - Produces CLI and parses user-inputs
- `Src/link.c` - Responsible for ELF and DWARF symbol linking (function names, variable names, code line numbers)
- `Include/control.h` - shared declarations for control component
- `Include/link.h` - shared declarations for link component
- `Test/` - Test programs for debugging examples and developoment of debugger.
- `Makefile` - Build automation

----
This is the repository that you are going to use **individually** for developing your project. Please use the resources provided in the module to learn about **plagiarism** and how plagiarism awareness can foster your learning.

Regarding the use of this repository, once a feature (or part of it) is developed and **working** or parts of your system are integrated and **working**, define a commit and push it to the remote repository. You may find yourself making a commit after a productive hour of work (or even after 20 minutes!), for example. Choose commit message wisely and be concise.

Please choose the structure of the contents of this repository that suits the needs of your project but do indicate in this file where the main software artefacts are located.
