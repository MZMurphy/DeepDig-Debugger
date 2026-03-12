#include <stdio.h>                                                                                                  
#include <stdlib.h>                                                                                               
#include <string.h>                                                                                               
#include <fcntl.h>
#include <unistd.h>
#include <elf.h>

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


    // FIND SYMTABA AND STEING TBAEL
    // Find .sym and its associated string table.
    Elf64_Shdr* symbol_tab_header = NULL;
    Elf64_Shdr* string_tab_header = NULL;

    for(int i = 0; i < elf_header.e_shnum; i++){
        if(section_headers[i].sh_type == SHT_SYMTAB){
            symbol_tab_header = &section_headers[i];
            string_tab_header = &section_headers[section_headers[i].sh_link];
            break;
        }
    }

    if(symbol_tab_header == NULL){
        fprintf(stderr, "link_load: no .symtab found (stripped binary?)\n");
        close(file_descriptor);
        return NULL;
    }    

    // EXTRACT FUNCTION SYMBOLS.
    int symbol_count = symbol_tab_header->sh_size / symbol_tab_header->sh_entsize;
    Elf64_Sym symbols[symbol_count];
    lseek(file_descriptor, symbol_tab_header->sh_offset, SEEK_SET);
    read(file_descriptor, symbols, symbol_tab_header->sh_size);

    char* string_table = (char*)malloc(string_tab_header->sh_size);
    lseek(file_descriptor, string_tab_header->sh_offset, SEEK_SET);
    read(file_descriptor, string_table, string_tab_header->sh_size);

    // Count functions and then allocate. Two-pass.
    int func_count = 0;
    for(int i = 0; i < symbol_count; i++){
        if(ELF64_ST_TYPE(symbols[i].st_info) == STT_FUNC && symbols[i].st_value != 0){func_count++;}
    }

    link_context* context = (link_context*)malloc(sizeof(link_context));
    context->symbols = (symbol_entry*)malloc(sizeof(symbol_entry) * func_count);
    context->count = func_count;

    int index = 0;
    for(int i = 0; i < symbol_count; i++){
          if(ELF64_ST_TYPE(symbols[i].st_info) == STT_FUNC && symbols[i].st_value != 0){
              context->symbols[index].name = strdup(string_table + symbols[i].st_name);
              context->symbols[index].address = symbols[i].st_value;
              index++;
          }
      }

      free(string_table);
      close(file_descriptor);
      return context;
}


// Takes link_context and the name of a function and returns the match address 
uint64_t link_resolve(link_context* context, const char* name)
{
    for(int i = 0; i < context->count; i++)
    {
        if(strcmp(context->symbols[i].name, name)==0){
            return context->symbols[i].address;
        }
    }
    return 0; // Not valid. shoudl swithc to 1 mayube 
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