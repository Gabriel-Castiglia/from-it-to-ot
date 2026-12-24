/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: host.c - loads a plugin with dlopen and looks up its functions by name,
   as a MainDevice does when it loads the user's application from a .so */
#include <stdio.h>
#include <dlfcn.h>       /* dlopen, dlsym, dlerror, dlclose                         */

int main(int argc, char *argv[])
{
    const char *path = (argc > 1) ? argv[1] : "./libplugin.so";
    void *h = dlopen(path, RTLD_NOW);                 /* NOW: resolve all at once   */
    if (!h) { fprintf(stderr, "dlopen: %s\n", dlerror()); return 1; }

    /* dlsym returns void*; we convert it to the function type we expect. Standard C
       does not guarantee that conversion (-Wpedantic warns about it); POSIX, which
       is where dlsym comes from, does guarantee it. */
    int  (*start)(void) = (int (*)(void))dlsym(h, "app_start");
    void (*cycle)(void) = (void (*)(void))dlsym(h, "app_cycle");
    int  (*count)(void) = (int (*)(void))dlsym(h, "app_cycles");
    if (!start || !cycle || !count) {
        fprintf(stderr, "dlsym: %s\n", dlerror());    /* the .so loaded, but...     */
        return 1;
    }
    start();
    for (int i = 0; i < 1000; i++) cycle();           /* the "cyclic loop"          */
    printf("host: the plugin counted %d cycles\n", count());
    dlclose(h);
    return 0;
}
