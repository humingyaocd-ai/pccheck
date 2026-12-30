#include "model.h"

/* Private to the executable. Set before entering any protected function. */
UP __stack_chk_guard;
I slow_search=1,allow_roles=0,allow_copy=0,low_impact=0,removable_only=0,no_pe_inspect=0;
__attribute__((noreturn,no_stack_protector)) void __stack_chk_fail(void) {
    ExitProcess(0xc0000409u);
    __builtin_trap();
}
typedef I (CALLBACK *RestrictDirs)(U);
typedef I (CALLBACK *DropCurrent)(S);
__attribute__((no_stack_protector)) void security_start(void) {
    if(!SystemFunction036(&__stack_chk_guard,sizeof(UP)) || !__stack_chk_guard)
        ExitProcess(5);
    H kernel=GetModuleHandleW(S_("kernel32.dll"));
    RestrictDirs restrictDirs=(RestrictDirs)GetProcAddress(kernel,"SetDefaultDllDirectories");
    if(!restrictDirs || !restrictDirs(0x800u)) {
        DropCurrent drop=(DropCurrent)GetProcAddress(kernel,"SetDllDirectoryW");
        if(!drop || !drop(S_(""))) ExitProcess(5);
    }
    slow_search=1; allow_copy=allow_roles=diag_enabled=low_impact=removable_only=no_pe_inspect=0;
}
