#ifndef LINK_H
#define LINK_H

#include <stdint.h>
#include <sys/types.h>


typedef struct{
    char* name;
    uint64_t address;
}symbol_entry;

typedef struct{
    symbol_entry* symbols;
    int count;
    // For dynamic binaries.
    int is_pie;  
    uint64_t base_address;
}link_context;



#ifdef __cplusplus
extern "C"{
#endif

link_context* link_load(const char* path);

void link_set_base(link_context* context, pid_t pid, const char* path);

uint64_t link_resolve(link_context* context, const char* name);

void link_free(link_context* context);
 
#ifdef __cplusplus
}
#endif

#endif // LINKH_H
