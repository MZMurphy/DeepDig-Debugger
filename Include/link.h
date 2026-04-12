#ifndef LINK_H
#define LINK_H

#include <stdint.h>
#include <sys/types.h>


typedef struct{
    char* name;
    uint64_t address;
}symbol_entry;

typedef struct{
    char* filename;
    uint32_t line;
    uint64_t address;
}line_entry;

typedef struct{
    symbol_entry* symbols;
    int count;
    // For dynamic binaries.
    int is_pie;
    uint64_t base_address;
    // For DWARF line number table.
    line_entry* lines;
    int line_count;
    // Directory containing the binary, used to resolve relative source paths.
    char* binary_dir;
}link_context;



#ifdef __cplusplus
extern "C"{
#endif

/**
* Parses the ELF binary located at the specified path. 
*
* Loads symbols from .symtab, .dynsym, and PLT stubs (from .rela.plt or .plt.sec).
* If .debug_line section found, it is parsed.
* 
* @param path File path to the target ELF binary.
*
* @returns link_context* containing all resolved symbols and line entries (allocated by heap). Returns NULL on failure and dev must call link_free().
*/
link_context* link_load(const char* path);

/**
* Finds the executable's runtime load address via /proc/<pid>/maps and stores it in context->base_address.
* For non-PIE (aka static) binaries there is no operation performed.
*
* @param context The structure (link_context) return by link_load().
* @param pid PID of the target process.
* @param path File path to the target executable.
*/
void link_set_base(link_context* context, pid_t pid, const char* path);


/**
* Searches the symbol table for a given function name and returns its runtime address.
*
* @param context The structure (link_context) retuned by link_load(),
* @param name The name of the function to find.
*
* @returns uint64_t The runtime memory address of the symbol. Returns 0 if the function name is not found. 
*/
uint64_t link_resolve(link_context* context, const char* name);

/**
* Searches for a given source filename and line number in the DWARF line table. Returns the corresponding runtime address.
*
*@param context The structure (link_context) returned by link_load().
*@param filename The source filename to look up.
*@param line The line number to search for.
*
*@returns uint64_t The runtime address of the matched line OR 0 if not found.
*/
uint64_t link_resolve_line(link_context* context, const char* filename, uint32_t line);


/**
* Finds the source line recorded whose address is closest to the given runtime address (less than or equal).
* This is what links and displays the source code when the debugger stops
*
*@param context The structure (link_context) returned by link_load().
*@param address The given address to lookup at runtime.
* 
*@returns line_entry* A pointer to the matching or close to matching record. NULL if not found.
*/
line_entry* link_resolve_address(link_context* context, uint64_t address);

/**
* Frees all memory allocated by link_load().
*
*@param context The link_context() structure to free. 
*/
void link_free(link_context* context);
 
#ifdef __cplusplus
}
#endif

#endif // LINK_H
