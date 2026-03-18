#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <libgen.h>
#include <unistd.h>
#include <elf.h>
#include <sys/types.h>
#include <stdint.h> // For UINT64+MAX.

// Project defined libraries. 
#include "../Include/link.h"

/*
    =========== Link Component ===========

    Purpose: Parses ELF symbol table of the target executable so we can resolve func names and 
    source line numbers to memory addresses, enabling function and line-number breakpoints.
    Will extend to line by line parsing w/ control.

    
    Symbols (with and without PIE/Dynamic bin offsets): 
        .symtab - for internal funcs 
        .dynsym - for external and imported funcs
        .*.plt.* - PLT stubs for imported funcs

    DWARF: Parses the .debug_line for a line number table.

    Current: ELF symbol resolution for function names, PIE offset, DWARF 5 for line numbe table parsing. 
    =========== Link Component ===========
*/


/**
* Parses DWARF 4 .debug_line section and maps line records to SOURCFILE:LINE pairs to address.
* Handles special, standard, and extended operations/opcodes of the DWARF 4 state machine.
* NOTE: requires target binary to be compiled with -g and -gdwarf-4 flags.
*
*@param context The structure (link_context) return by link_load() to populate with line entries.
*@param data Pointer to the start of the .debug_line section.
*@param section_size is the size of the .debug_line section in bytes.
*/
static void dwarf_parse_lines(link_context* context, uint8_t* data, uint64_t section_size)
{
    uint8_t* data_ptr = data;
    uint8_t* data_end = data + section_size;

    while(data_ptr < data_end){
        // PARSE COMPILATION UNIT HEADER.
        // Multiple compilation units can be contained back to back in a .debug_line section.
        // Each starts with a length field so we know where the next one begins.
        uint32_t unit_length = *(uint32_t*)data_ptr; data_ptr += 4;
        uint8_t* unit_end    = data_ptr + unit_length;

        uint16_t version = *(uint16_t*)data_ptr; data_ptr += 2;
        if(version != 4){
            fprintf(stderr, "dwarf_parse_lines: unsupported DWARF version %d (expected 4)\n", version);
            data_ptr = unit_end;
            continue;
        }

        data_ptr += 4; // header_length. skip, we track position manually.

        uint8_t minimum_instruction_length = *data_ptr++;
        uint8_t maximum_operations_per_instruction = *data_ptr++; // Required by DWARF 4, not used here.
        uint8_t default_is_stmt = *data_ptr++;
        int8_t  line_base = (int8_t)*data_ptr++;
        uint8_t line_range = *data_ptr++;
        uint8_t opcode_base = *data_ptr++;

        // Skip standard opcode lengths table (one byte per opcode, opcodes 1 to opcode_base-1).
        data_ptr += opcode_base - 1;

        // READ INCLUDE DIRECTORIES.
        // 1-indexed in DWARF 4. Index 0 is the compilation directory, not stored here.
        // Placeholder at [0] keeps indexing correct without offset arithmetic later.
        char* include_directories[256];
        int directory_count = 1;
        include_directories[0] = (char*)"";
        while(*data_ptr != 0){
            include_directories[directory_count++] = (char*)data_ptr;
            while(*data_ptr != 0){ data_ptr++; }
            data_ptr++; // consume null terminator.
        }
        data_ptr++; // consume the empty string that terminates the directory list.

        // READ FILE NAME TABLE.
        // Each entry: name (string), dir_index (ULEB128), mod_time (ULEB128), file_size (ULEB128).
        // 1-indexed for the same reason as directories. Terminated by a null byte.
        char* filenames[256];
        int filename_count = 1;
        filenames[0] = (char*)"";
        while(*data_ptr != 0){
            char* file_name = (char*)data_ptr;
            while(*data_ptr != 0){ data_ptr++; } data_ptr++; // consume name.
            uint32_t dir_index = 0;
            while(*data_ptr & 0x80){ dir_index |= (*data_ptr++ & 0x7F); } dir_index |= *data_ptr++; // dir_index ULEB128.
            while(*data_ptr & 0x80){ data_ptr++; } data_ptr++; // mod_time ULEB128.
            while(*data_ptr & 0x80){ data_ptr++; } data_ptr++; // file_size ULEB128.
            char full_path[512];
            if(dir_index > 0 && include_directories[dir_index][0] != '\0'){
                snprintf(full_path, sizeof(full_path), "%s/%s", include_directories[dir_index], file_name);
            } else {
                snprintf(full_path, sizeof(full_path), "%s", file_name);
            }
            filenames[filename_count++] = strdup(full_path);
        }
        data_ptr++; // consume the null byte that terminates the file name table.

        // INIT STATE MACHINE REGISTERS
        uint64_t state_machine_address = 0; // Current machine address.
        uint32_t state_machine_line = 1;    // Current source line number
        uint32_t state_machine_file = 1; // Index into the file name table above.
        int state_machine_is_stmt = default_is_stmt; // Marks rec breakpoint locations.
         // ^^ These are the DWARF 4 default values at the start of each compilation unit.
        
        while(data_ptr < unit_end){
            uint8_t opcode = *data_ptr++;

            if(opcode >= opcode_base){  // Encodes both an address advance adn a line advcance in a single byte.
                int adjusted_opcode = opcode - opcode_base;
                state_machine_address += (adjusted_opcode / line_range) * minimum_instruction_length;
                state_machine_line += line_base + (adjusted_opcode % line_range);

                // Emit row into line table.
                context->lines = (line_entry*)realloc(context->lines, sizeof(line_entry) * (context->line_count + 1));
                context->lines[context->line_count].filename = strdup(filenames[state_machine_file]);
                context->lines[context->line_count].line = state_machine_line;
                context->lines[context->line_count].address = state_machine_address;
                context->line_count++;
            } else if (opcode == 0) {
                // OPCODE EXTENDED
                uint64_t extended_opcode_len = 0;
                int shift = 0;
                uint8_t byte;
                do{
                    byte = *data_ptr++; // read next byte and advance the cursor.
                    extended_opcode_len |= (uint64_t)(byte & 0x7f) << shift; // mask off high but, shift into place.
                    shift +=7;  // contributes 7 bits up for next byte.
                }while(byte & 0x80); // set the high bit, more bytes incoming.
            
                uint8_t extended_opcode_type = *data_ptr++;

                if(extended_opcode_type == 1){
                    // Emit final row then reset the registers (DW_LNE_end_srequence).
                    context->lines = (line_entry*)realloc(context->lines, sizeof(line_entry) * (context->line_count + 1));
                    context->lines[context->line_count].filename = strdup(filenames[state_machine_file]);
                    context->lines[context->line_count].line = state_machine_line;
                    context->lines[context->line_count].address = state_machine_address;
                    context->line_count++;


                    // RESET ALL STATE MACHINES
                    state_machine_address = 0; 
                    state_machine_line= 1;
                    state_machine_file = 1; 
                    state_machine_is_stmt = default_is_stmt;
                }else if(extended_opcode_type == 2){
                    // Sets address register to an absolute.
                    // DW_LNE_set_address
                    state_machine_address = *(uint64_t*)data_ptr;
                    data_ptr += 8;
                }else{
                    data_ptr += extended_opcode_len - 1; // skip the unknown extended opcode.
                }
            } else {
                // STANDARD OPCODE. 
                  switch(opcode){
                      case 1: // DW_LNS_copy: emit a row.
                          context->lines = (line_entry*)realloc(context->lines,
                              sizeof(line_entry) * (context->line_count + 1));
                          context->lines[context->line_count].filename = strdup(filenames[state_machine_file]);
                          context->lines[context->line_count].line = state_machine_line;
                          context->lines[context->line_count].address = state_machine_address;
                          context->line_count++;
                          break;
                      case 2: { // DW_LNS_advance_pc.
                          uint64_t advance_amount = 0; int shift = 0; uint8_t current_byte;
                          do { current_byte = *data_ptr++; advance_amount |= (uint64_t)(current_byte & 0x7f) << shift; shift += 7; } while(current_byte & 0x80);
                          state_machine_address += advance_amount * minimum_instruction_length;
                          break;
                      }
                      case 3: { // DW_LNS_advance_line (signed).
                          int64_t delta = 0; int shift = 0; uint8_t current_byte;
                          do { current_byte = *data_ptr++; delta |= (uint64_t)(current_byte & 0x7f) << shift; shift += 7; } while(current_byte & 0x80);
                          if(delta & (1LL << (shift - 1))){ delta |= -(1LL << shift); }
                          state_machine_line += delta;
                          break;
                      }
                      case 4: { // DW_LNS_set_file.
                          uint64_t file_index = 0; int shift = 0; uint8_t current_byte;
                          do { current_byte = *data_ptr++; file_index |= (uint64_t)(current_byte & 0x7f) << shift; shift += 7; } while(current_byte & 0x80);
                          state_machine_file = (uint32_t)file_index;
                          break;
                      }
                      case 5: { // DW_LNS_set_column: consume ULEB128, not used.
                          while(*data_ptr & 0x80){ data_ptr++; } data_ptr++;
                          break;
                      }
                      case 6:  // DW_LNS_negate_stmt.
                          state_machine_is_stmt = !state_machine_is_stmt; break;
                      case 7:  // DW_LNS_set_basic_block: no operand.
                          break;
                      case 8: { // DW_LNS_const_add_pc.
                          int adjusted = (255 - opcode_base);
                          state_machine_address += (adjusted / line_range) * minimum_instruction_length;
                          break;
                      }
                      case 9:  // DW_LNS_fixed_advance_pc: 2-byte, not scaled.
                          state_machine_address += *(uint16_t*)data_ptr; data_ptr += 2; break;
                      case 10: // DW_LNS_set_prologue_end: no operand.
                      case 11: // DW_LNS_set_epilogue_begin: no operand.
                          break;
                      case 12: { // DW_LNS_set_isa: consume ULEB128, not used.
                          while(*data_ptr & 0x80){ data_ptr++; } data_ptr++;
                          break;
                      }
                      default: break;
                }
            }
        } // End state machine loop.

        for(int i = 1; i < filename_count; i++){ free(filenames[i]); }
        data_ptr = unit_end; // Advance to next compilation unit.
    }

}
   

link_context* link_load(const char* file_path)
{  
    // OPEN AND VALIDATE ELF HEADER.
    int file_descriptor = open(file_path, O_RDONLY);
    
    if(file_descriptor < 0){
        perror("link_load: open failed");
        return NULL;
    }
    
    // Read section headers into an array.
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


    // FIND SECTION HEADER TABLE.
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
    char abs_binary_path[4096];
    if(realpath(file_path, abs_binary_path) != NULL){
        context->binary_dir = strdup(dirname(abs_binary_path));
    } else {
        context->binary_dir = strdup(".");
    }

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
    Elf64_Shdr* plt_sec_hdr  = NULL; // .plt.sec. present on IBT/CET binaries. 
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
    
    // DWARF PARSEING FOR LINE NUMBER TABLE
    // NEEDS BINARY COMPILED WITH -g -gdwarf-4 (in the provided MAKEFILE).
    context->lines = NULL;
    context->line_count = 0;
    
    Elf64_Shdr* section_name_string_table_header = &section_headers[elf_header.e_shstrndx];
    char* section_name_string_table = (char*)malloc(section_name_string_table_header->sh_size);
    lseek(file_descriptor, section_name_string_table_header->sh_offset, SEEK_SET);
    read(file_descriptor, section_name_string_table, section_name_string_table_header->sh_size);
    
    for(int i = 0; i < elf_header.e_shnum; i++){
        if(strcmp(section_name_string_table + section_headers[i].sh_name, ".debug_line") == 0){
            uint8_t* debug_line_data = (uint8_t*)malloc(section_headers[i].sh_size);
            lseek(file_descriptor, section_headers[i].sh_offset, SEEK_SET);
            read(file_descriptor, debug_line_data, section_headers[i].sh_size);

            dwarf_parse_lines(context, debug_line_data, section_headers[i].sh_size);

            free(debug_line_data);
            break;
        }
    }

    free(section_name_string_table);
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
    for(int i = 0; i < context->count; i++){
        if(strcmp(context->symbols[i].name, name) == 0){
            return context->symbols[i].address + context->base_address;
        }
    }
    return 0;
}

// Takes link_context, a source filename, and line number and returns the match address
uint64_t link_resolve_line(link_context* context, const char* filename, uint32_t line)
{
    for(int i = 0; i < context->line_count; i++){
        const char* stored = context->lines[i].filename;
        const char* stored_base = strrchr(stored, '/');
        stored_base = stored_base ? stored_base + 1 : stored;
        if(context->lines[i].line == line && (strcmp(stored, filename) == 0 || strcmp(stored_base, filename) == 0)){
            return context->lines[i].address + context->base_address;
        }
    }
    return 0;
}

line_entry* link_resolve_address(link_context* context, uint64_t address){
    line_entry* best_match = NULL;
    uint64_t best_distance = UINT64_MAX;
    
    for(int i = 0; i < context->line_count; i++){
        uint64_t entry_address = context->lines[i].address + context->base_address;
        if(entry_address <= address){
            uint64_t distance = address - entry_address;
            if(distance < best_distance){
                best_distance = distance;
                best_match = &context->lines[i];
            }
        }
    }
    if(best_distance > 0x100000){ return NULL; } // Reject matches from unrelated regions (e.g. dynamic linker).
    return best_match;
}


// Free everything
void link_free(link_context* context)
{
    for(int i =0; i < context->count; i++){
        free(context->symbols[i].name);
    }
    free(context->symbols);
    for(int i = 0; i < context->line_count; i++){
        free(context->lines[i].filename);
    }
    free(context->lines);
    free(context->binary_dir);
    free(context);
}