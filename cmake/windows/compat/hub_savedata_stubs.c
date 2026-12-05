/*
 * Link-time stubs for the AliceHub (Hub) executable on Windows.
 *
 * The Hub links xsystem4's savedata.c (through AliceHub_save_codec) only for
 * savedata_export_pc_file_with_ain(). The rest of savedata.c references the
 * xsystem4 VM, which the Hub does not contain. On ELF targets (Linux, Switch)
 * --gc-sections discards those unreferenced functions before undefined
 * symbols are reported; the PE/COFF linker reports them first. These stubs
 * satisfy the linker; they are unreachable from the Hub, and abort loudly if
 * that ever changes.
 *
 * If savedata.c starts referencing another VM symbol, the Windows link fails
 * with "undefined reference to `name'": add the name to the list below.
 */
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

static void alicehub_hub_unreachable(const char *name)
{
    fprintf(stderr, "AliceHub: unreachable xsystem4 VM function called: %s\n", name);
    abort();
}

#define HUB_VM_STUB(name) \
    void name(void); \
    void name(void) { alicehub_hub_unreachable(#name); }

HUB_VM_STUB(_vm_error)
HUB_VM_STUB(ain_type_slot_width)
HUB_VM_STUB(alloc_array)
HUB_VM_STUB(alloc_page)
HUB_VM_STUB(alloc_struct)
HUB_VM_STUB(array_type)
HUB_VM_STUB(delegate_clear)
HUB_VM_STUB(delete_page)
HUB_VM_STUB(display_sjis0)
HUB_VM_STUB(display_sjis1)
HUB_VM_STUB(elem_value_fini)
HUB_VM_STUB(exit_unref)
HUB_VM_STUB(gamedir_path)
HUB_VM_STUB(global_get)
HUB_VM_STUB(global_set)
HUB_VM_STUB(heap_alloc_page)
HUB_VM_STUB(heap_alloc_slot)
HUB_VM_STUB(heap_alloc_string)
HUB_VM_STUB(heap_get_page)
HUB_VM_STUB(heap_get_string)
HUB_VM_STUB(heap_ref)
HUB_VM_STUB(heap_set_page)
HUB_VM_STUB(modifier_on_config_loaded)
HUB_VM_STUB(modifier_on_globals_loaded)
HUB_VM_STUB(page_index_valid)
HUB_VM_STUB(savedir_path)
HUB_VM_STUB(string_index_valid)
HUB_VM_STUB(v12_array_length)
HUB_VM_STUB(v12_array_new)
HUB_VM_STUB(variable_fini)
HUB_VM_STUB(variable_full_type)
HUB_VM_STUB(variable_init_typed)
HUB_VM_STUB(variable_initval)
HUB_VM_STUB(variable_initval_typed)
HUB_VM_STUB(variable_set)
HUB_VM_STUB(variable_type)

/* Data symbols (types are irrelevant: nothing in the Hub reads them). */
void *ain;
void *heap;
size_t heap_size;
_Alignas(16) unsigned char config[8192];
bool game_escalayer_reboot;
bool game_haharanman;
bool game_haruka;
bool game_maman;
bool game_night_remaster;
bool game_pascha3;
bool game_rance01;
