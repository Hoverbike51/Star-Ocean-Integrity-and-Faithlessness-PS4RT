/* SPDX-License-Identifier: GPL-2.0-or-later */
#include "../src/runtime_thread.c"
#include <assert.h>

void runtime_thread_keys_cleanup(void) {}
uintptr_t runtime_lookup(const RuntimeExport *table,size_t count,const char *name) {
    (void)table; (void)count; (void)name; return 0;
}

int main(int argc,char **argv) {
    assert(argc==2);
    const int windows=!strcmp(argv[1],"windows");
    if (windows) assert(SetEnvironmentVariableW(L"SO5_THREAD_AFFINITY",L"windows"));
    else {
        SetEnvironmentVariableW(L"SO5_THREAD_AFFINITY",NULL);
        assert(!GetEnvironmentVariableW(L"SO5_THREAD_AFFINITY",NULL,0));
    }
    GROUP_AFFINITY before={0},after={0};
    assert(GetThreadGroupAffinity(GetCurrentThread(),&before));
    GuestThread test={0};
    test.attr.prio=DEFAULT_PRIO;
    test.attr.affinity=1;
    current=&test;
    publish(&test);
    const DWORD_PTR expected=native_affinity(1);
    assert(expected);
    apply_native_scheduling(&test);
    assert(GetThreadGroupAffinity(GetCurrentThread(),&after));
    assert(after.Mask==(windows ? before.Mask : expected));
    assert(after.Group==before.Group);
    assert(GetThreadPriority(GetCurrentThread())==THREAD_PRIORITY_NORMAL);
    assert(test.attr.affinity==1);
    assert(!strcmp(so5_diag_thread_affinity_name(),windows ? "windows-scheduler" : "standard"));
    assert(SetEnvironmentVariableW(L"SO5_THREAD_AFFINITY",windows ? L"standard" : L"windows"));
    assert(thread_set_affinity(&test,2)==0);
    assert(thread_set_prio(&test,550)==0);
    assert(GetThreadPriority(GetCurrentThread())==THREAD_PRIORITY_ABOVE_NORMAL);
    assert(GetThreadGroupAffinity(GetCurrentThread(),&after));
    assert(after.Mask==(windows ? before.Mask : native_affinity(2)));
    assert(test.attr.affinity==2);
    return 0;
}
