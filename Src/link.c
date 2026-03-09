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



link_context* link_load(const char* path)
{   

    // OPEN AND VAL ELF HEADER
    int file_descriptor = open(path, O_RDONLY);
    /**
    if(fd < 0){
        perror("link_load: open failed")
    }
    
    */
    // Read section headers into an array
    Elf64_Ehdr header; 
    read(file_descriptor, &header, sizeof(header));

    if(header.e_ident[0] != 0x7f ||
         header.e_ident[1] != 'E'  ||
         header.e_ident[2] != 'L'  ||
         header.e_ident[3] != 'F'){
          fprintf(stderr, "link_load: not a valid ELF binary.\n");
          close(file_descriptor);
          return NULL;
    }

    if(header.e_ident[EI_CLASS] != ELFCLASS64){
        fprintf(stderr, "link_load: only 64-bit ELF supported.\n");
        close(file_descriptor);
        return NULL;
    }


    // FUIND SECTION HEADER TABLE
    // Read section headers into array.
    Elf64_Shdr section_headers[headers.e_shnum];
    lseek(file_descriptor, header.e_shoff, SEEK_SET);
    read(file_descriptor, section_headers, sizeof(Elf64_Shdr)*header.e_shnum);


    // FIND SYMTABA AND STEING TBAEL
    // Find .sym and its associated string table.
    Elf64_Shdr* symbol_tab_header = NULL;
    Elf64_Shdr* string_tab_header = NULL;

    for(int i = 0; header.e_shnum; i++){
        if(section_headers[i].sh_type == SYM_SYMTAB){
            symbol_tab_header = &section_headers[i];
            string_tab_header = [section_headers[i].sh_link];
            break;
        }
    }

    if(symbol_tab_header == NULL){
        fprintf(stderr, "link_load: no .symtab found (stripped binary?)\n");
        close(file_descriptor);
        return NULL;
    }    

    // EXTRACT FUNCTION SYMBOLS.
}