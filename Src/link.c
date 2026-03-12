#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <elf.h>
#include <sys/types.h>

// Project defined libraries. 
#include "../Include/link.h"

/*
    =========== Link Component ===========

    Purpose: Parses ELF symbol table of the target executable so we can resolv func names
    to memory addresses, enabling breakpoints that use function names/symbols.
    
    Current: in progress
    =========== Link Component ===========
*/



link_context* link_load(const char* file_path)
{  
    // OPEN AND VAL ELF HEADER
    int file_descriptor = open(file_path, O_RDONLY);
    
    if(file_descriptor < 0){
        perror("link_load: open failed");
        return NULL;
    }
    
    // Read section headers into an array
    Elf64_Ehdr elf_header;
    read(file_descriptor, &elf_header, sizeof(elf_header));

    if(elf_header.e_ident[0] != 0x7f ||
         elf_header.e_ident[1] != 'E'  ||
         elf_header.e_ident[2] != 'L'  ||
         elf_header.e_ident[3] != 'F'){
          fprintf(stderr, "link_load: not a valid ELF binary.\n");
          close(file_descriptor);
          return NULL;
    }

    if(elf_header.e_ident[EI_CLASS] != ELFCLASS64){
        fprintf(stderr, "link_load: only 64-bit ELF supported.\n");
        close(file_descriptor);
        return NULL;
    }


    // FUIND SECTION HEADER TABLE
    // Read section headers into array.
    Elf64_Shdr section_headers[elf_header.e_shnum];
    lseek(file_descriptor, elf_header.e_shoff, SEEK_SET);
    read(file_descriptor, section_headers, sizeof(Elf64_Shdr)*elf_header.e_shnum);


    // FIND .symtab AND .dynsym (+ STRING TABLES).
    Elf64_Shdr* symbol_tab_header = NULL;   // .symtab: full symbol table, present in unstripped binaries.
    Elf64_Shdr* string_tab_header  = NULL;  // .strtab: string table for .symtab.
    Elf64_Shdr* dyn_sym_header     = NULL;  // .dynsym: dynamic symbol table, present in dynamic binaries.
    Elf64_Shdr* dyn_str_header     = NULL;  // .dynstr: string table for .dynsym.

    for(int i = 0; i < elf_header.e_shnum; i++){
        if(section_headers[i].sh_type == SHT_SYMTAB){
            symbol_tab_header = &section_headers[i];
            string_tab_header = &section_headers[section_headers[i].sh_link];
        }
        // .dynsym added to support external symbol resolution on dynamically linked binaries.
        // External functions (puts, printf etc.) are absent from .symtab but present here.
        if(section_headers[i].sh_type == SHT_DYNSYM){
            dyn_sym_header = &section_headers[i];
            dyn_str_header = &section_headers[section_headers[i].sh_link];
        }
    }

    if(symbol_tab_header == NULL && dyn_sym_header == NULL){
        fprintf(stderr, "link_load: no .symtab or .dynsym found (stripped binary?)\n");
        close(file_descriptor);
        return NULL;
    }

    // EXTRACT FUNCTION SYMBOLS.
    // Two-pass: count then fill. This is PASS 1 - count STT_FUNC entries across both tables.
    int func_count = 0;

    Elf64_Sym* symtab_syms = NULL;
    char* symtab_strs = NULL;
    int symtab_count = 0;

    if(symbol_tab_header != NULL){
        symtab_count = symbol_tab_header->sh_size / symbol_tab_header->sh_entsize;
        symtab_syms = (Elf64_Sym*)malloc(symbol_tab_header->sh_size);
        lseek(file_descriptor, symbol_tab_header->sh_offset, SEEK_SET);
        read(file_descriptor, symtab_syms, symbol_tab_header->sh_size);

        symtab_strs = (char*)malloc(string_tab_header->sh_size);
        lseek(file_descriptor, string_tab_header->sh_offset, SEEK_SET);
        read(file_descriptor, symtab_strs, string_tab_header->sh_size);

        for(int i = 0; i < symtab_count; i++){
            if(ELF64_ST_TYPE(symtab_syms[i].st_info) == STT_FUNC && symtab_syms[i].st_value != 0){func_count++;}
        }
    }

    Elf64_Sym* dynsym_syms = NULL;
    char* dynsym_strs = NULL;
    int dynsym_count = 0;

    if(dyn_sym_header != NULL){
        dynsym_count = dyn_sym_header->sh_size / dyn_sym_header->sh_entsize;
        dynsym_syms = (Elf64_Sym*)malloc(dyn_sym_header->sh_size);
        lseek(file_descriptor, dyn_sym_header->sh_offset, SEEK_SET);
        read(file_descriptor, dynsym_syms, dyn_sym_header->sh_size);

        dynsym_strs = (char*)malloc(dyn_str_header->sh_size);
        lseek(file_descriptor, dyn_str_header->sh_offset, SEEK_SET);
        read(file_descriptor, dynsym_strs, dyn_str_header->sh_size);

        for(int i = 0; i < dynsym_count; i++){
            if(ELF64_ST_TYPE(dynsym_syms[i].st_info) == STT_FUNC && dynsym_syms[i].st_value != 0){func_count++;}
        }
    }

    link_context* context = (link_context*)malloc(sizeof(link_context));
    context->symbols = (symbol_entry*)malloc(sizeof(symbol_entry) * func_count);
    context->count = func_count;
    context->is_pie = (elf_header.e_type == ET_DYN);
    context->base_address = 0;

    // fill.symtab first then .dynsym. This is pass 2. 
    int index = 0;
    if(symtab_syms != NULL){
        for(int i = 0; i < symtab_count; i++){
            if(ELF64_ST_TYPE(symtab_syms[i].st_info) == STT_FUNC && symtab_syms[i].st_value != 0){
                context->symbols[index].name    = strdup(symtab_strs + symtab_syms[i].st_name);
                context->symbols[index].address = symtab_syms[i].st_value;
                index++;
            }
        }
    }
    if(dynsym_syms != NULL){
        for(int i = 0; i < dynsym_count; i++){
            if(ELF64_ST_TYPE(dynsym_syms[i].st_info) == STT_FUNC && dynsym_syms[i].st_value != 0){
                context->symbols[index].name    = strdup(dynsym_strs + dynsym_syms[i].st_name);
                context->symbols[index].address = dynsym_syms[i].st_value;
                index++;
            }
        }
    }

    
    /*
    PLT SYMBOL RESOLUTION.
     Added in feature/dynamic-symbol-resolution-elf to resolve external functions on dynamic binaries.
     External symbols have st_value == 0 in .dynsym so cannot be found via symbol tables alone.
     The binary contains a PLT stub for each imported function at a calculable address.
     .rela.plt maps each PLT slot index to a .dynsym symbol name.
     .plt is SHT_PROGBITS so found by name via shstrtab rather than section type.
     On modern binaries with IBT/CET, callable stubs live in .plt.sec (no header offset).
     On older binaries only .plt exists; header size derived as: plt_size - (rela_count * entry_size).
     Stub address for slot i: plt_base + header_size + (i * entry_size).
    */
    

    Elf64_Shdr* shstrtab_hdr = &section_headers[elf_header.e_shstrndx];
    char* shstrtab = (char*)malloc(shstrtab_hdr->sh_size);
    lseek(file_descriptor, shstrtab_hdr->sh_offset, SEEK_SET);
    read(file_descriptor, shstrtab, shstrtab_hdr->sh_size);

    Elf64_Shdr* plt_hdr      = NULL;
    Elf64_Shdr* plt_sec_hdr  = NULL; // .plt.sec: present on IBT/CET binaries, holds the callable stubs.
    Elf64_Shdr* rela_plt_hdr = NULL;
    for(int i = 0; i < elf_header.e_shnum; i++){
        char* secname = shstrtab + section_headers[i].sh_name;
        if(strcmp(secname, ".plt")      == 0) plt_hdr      = &section_headers[i];
        if(strcmp(secname, ".plt.sec")  == 0) plt_sec_hdr  = &section_headers[i];
        if(strcmp(secname, ".rela.plt") == 0) rela_plt_hdr = &section_headers[i];
    }
    free(shstrtab);

    // If .plt.sec is present we prefer it. 
    // It enteries map directly to .rela.plt with no header.
    Elf64_Shdr* active_plt = (plt_sec_hdr != NULL) ? plt_sec_hdr : plt_hdr;

    if(active_plt != NULL && rela_plt_hdr != NULL && dynsym_syms != NULL && dynsym_strs != NULL){
        int      plt_entry_size  = (active_plt->sh_entsize > 0) ? (int)active_plt->sh_entsize : 16;
        int      rela_count      = rela_plt_hdr->sh_size / sizeof(Elf64_Rela);
        uint64_t plt_header_size = (plt_sec_hdr != NULL) ? 0
                                 : active_plt->sh_size - ((uint64_t)rela_count * plt_entry_size);
        uint64_t plt_base        = active_plt->sh_addr;

        Elf64_Rela* relas = (Elf64_Rela*)malloc(rela_plt_hdr->sh_size);
        lseek(file_descriptor, rela_plt_hdr->sh_offset, SEEK_SET);
        read(file_descriptor, relas, rela_plt_hdr->sh_size);

        context->symbols = (symbol_entry*)realloc(context->symbols,
            sizeof(symbol_entry) * (context->count + rela_count));

        for(int i = 0; i < rela_count; i++){
            int sym_idx = ELF64_R_SYM(relas[i].r_info);
            if(sym_idx == 0){ continue; } // Skip null/resolver entry.
            char*    sym_name = dynsym_strs + dynsym_syms[sym_idx].st_name;
            uint64_t plt_addr = plt_base + plt_header_size + (uint64_t)i * plt_entry_size;
            context->symbols[context->count].name    = strdup(sym_name);
            context->symbols[context->count].address = plt_addr;
            context->count++;
        }

        free(relas);
    }
    
    
    //  END OF PLT SYMBOL RESOLUTION 

    free(symtab_syms); free(symtab_strs);
    free(dynsym_syms); free(dynsym_strs);
    close(file_descriptor);
    return context;
}




// For PIE/dynamic binararies only. Result found in context->base_address.
// Read the /proc/<pid>/maps to find the base address of the loaded executable.
void link_set_base(link_context* context, pid_t pid, const char* path)
{
    if(!context->is_pie){ return; } // Static/non-PIE means symbol addresses are already absolute.

    char maps_path[64];
    snprintf(maps_path, sizeof(maps_path), "/proc/%d/maps", pid);

    char abs_path[4096];
    if(realpath(path, abs_path) == NULL){
        perror("link_set_base: realpath failed");
        return;
    }

    FILE* maps = fopen(maps_path, "r");
    if(maps == NULL){
        perror("link_set_base: fopen /proc/pid/maps failed");
        return;
    }

    char line[512];
    while(fgets(line, sizeof(line), maps)){
        if(strstr(line, abs_path) != NULL){
            uint64_t base;
            sscanf(line, "%lx-", &base);
            context->base_address = base;
            fclose(maps);
            return;
        }
    }

    fprintf(stderr, "link_set_base: could not find %s in /proc/%d/maps\n", abs_path, pid);
    fclose(maps);
}

// Takes link_context and the name of a function and returns the match address
uint64_t link_resolve(link_context* context, const char* name)
{
    for(int i = 0; i < context->count; i++)
    {
        if(strcmp(context->symbols[i].name, name)==0){
            return context->symbols[i].address + context->base_address;
        }
    }
    return 0;
}
// Free everything
void link_free(link_context* context)
{
    for(int i =0; i < context->count; i++){
        free(context->symbols[i].name);
    }
    free(context->symbols);
    free(context);
}