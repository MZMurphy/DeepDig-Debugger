# DeepDig - Single-threaded C/C++ Debugger with Command-line Visualisations for Linux
    Prereqs: Debian 12+, gcc/g++, targets compiled with `-g -gdwarf-4`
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

### Launch a new process
```bash
./Src/debugger ./Test/<target_name>
```

### Launch with an initial breakpoint
```bash
./Src/debugger ./Test/<target_name> 0x[ADDRESS]
```
The initial breakpoint accepts a hex address only. Symbol names and `file:line` are supported inside the CLI via `halt`.

### Attach to an existing process
```bash
./Src/debugger --pid [PID]
./Src/debugger -P [PID]
```
### CLI Commands

| Command | Short | Description |
| :-------- | :-------- | :-------- |
| dig | d | Step-into: single-step one instruction |
| go | g | Step-over: skip CALL instructions |
| run | r | Continue execution until next breakpoint or watchpoint |
| halt [address/function/fileline] | h [address/function/fileline] | Set software breakpoint (hex address, symbol name, or file:line) |
| watch [address] | wp [address] | Set hardware watchpoint (hex address of global symbols) |
| delete bp [n] | del bp [n] | Remove breakpoint at index n |
| delete wp [n] | del wp [n] | Remove watchpoint at index n |
| info | i | List available info sub-commands |
| info bp | | List active breakpoints |
| info wp | | List active watchpoints |
| info regs | | Display general-purpose registers |
| info mem [address] | | Display 8 bytes of memory at hex address |
| exit | e | Terminate debugger |

### Useful Shell Commands
##### Find a hex address (e.g. launch time breakpoint): 
```bash
1. readelf -s ./path/<target_static_name> | grep -w main # If address is 0000000000401725, copy 401725.

# Then plug the address into the debugger call: 
2. ./Src/debugger ./Test/<static_target_name> 0xADDRESS # E.g. 0x401725
```

##### Find target PID (for --pid attachment mode)
```bash
ps aux | grep [process_name]
```

### General Make Commands:
- `make` - build the debugger.
- `make tests` - build test binaries.
- `make build` - build everything (debugger+tests).
- `make clean` - remove binaries.

## Project Structure


```                                                                                                                                                     
  mm1053/                                                                                                                                          
  ├── Src/                                                                                                                      
  │   ├── core.c          - Core debugger component.
  │   ├── control.cpp     - CLI and user-input.parsing                                                                                                    
  │   |── link.c          - ELF/DWARF symbol and line number linking.
  |   └── tui_interface.c - Ncurses TUI rendering. 
  ├── Include/                                                      
  │   ├── control.h       - Shared declarations for control component.
  │   ├── link.h          - Shared declarations for link component.
  ├── link.h              - Shared declarations for tui component.                                                                                         
  │   └── debug.h         - Debug print macro.                                                                                                                
  ├── Test/               - Test programs.                                                                                                                 
  └── Makefile            - Build automation.                                                                                                                            
  ```    
Tree generated with [tree.nathanfriend.com](https://tree.nathanfriend.com/) 

----

*This is the repository that you are going to use **individually** for developing your project. Please use the resources provided in the module to learn about **plagiarism** and how plagiarism awareness can foster your learning.*

*Regarding the use of this repository, once a feature (or part of it) is developed and **working** or parts of your system are integrated and **working**, define a commit and push it to the remote repository. You may find yourself making a commit after a productive hour of work (or even after 20 minutes!), for example. Choose commit message wisely and be concise.*

*Please choose the structure of the contents of this repository that suits the needs of your project but do indicate in this file where the main software artefacts are located.*
