/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* app_api.h - the entry points that the stack looks up by name */
#define APP_EXPORT __attribute__((visibility("default")))

APP_EXPORT int  app_start(void);
APP_EXPORT void app_cycle(void);
APP_EXPORT void app_stop(void);
