#ifndef LINK_H
#define LINK_H

#include <stdint.h>


typedef struct{
    char* name;
    uint64_t address;
}symbol_entry;

typedef struct{
    symbol_entry* symbols;
    int count;
}link_context;



#ifdef __cplusplus
extern "C"{
#endif

link_context* link_load(const char* path)


 
#ifdef __cplusplus
}
#endif

#endif // LINKH_H
