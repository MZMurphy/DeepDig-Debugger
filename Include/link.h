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
}link_context;



#ifdef __cplusplus
extern "C"{
#endif

link_context* link_load(const char* path);

void link_set_base(link_context* context, pid_t pid, const char* path);

uint64_t link_resolve(link_context* context, const char* name);

uint64_t link_resolve_line(link_context* context, const char* filename, uint32_t line);

void link_free(link_context* context);
 
#ifdef __cplusplus
}
#endif

#endif // LINKH_H
