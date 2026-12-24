/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 20_app_old.c - an application written the usual way: it does its work inside
   app_cycle, in the MainDevice thread. It copies the inputs to the outputs (mirror).
   gcc -shared -fPIC 20_app_old.c -o libapp_old.so                              */
#include <stdint.h>

struct image { volatile uint32_t inputs, outputs; };
extern struct image *md_image(void);     /* exported by the MainDevice              */
static struct image *im;

int  app_init(void)  { im = md_image(); return 0; }
void app_cycle(void) { im->outputs = im->inputs; }
void app_exit(void)  { }
