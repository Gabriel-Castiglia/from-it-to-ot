# SPDX-License-Identifier: GPL-2.0-only
# Copyright (C) 2026 M. Gabriel Castiglia
# Makefile - compiles only what changed. Recipes start with a TAB.
# CC with = and not with ?=: make already ships with CC=cc, and ?= would not override it.
CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -Wpedantic -Wconversion -MMD -MP
LDFLAGS =

# the sources; from them come the objects (main.o sensor.o) and the header
# dependencies that -MMD writes (main.d sensor.d)
SRC := main.c sensor.c
OBJ := $(SRC:.c=.o)
DEP := $(OBJ:.o=.d)
BIN := app

all: $(BIN)

# link: needed if any .o changed
$(BIN): $(OBJ)
	$(CC) $(OBJ) -o $@ $(LDFLAGS)

# compile each .c on its own
%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

# ask for debug and release without -j: clean has to finish before compiling
debug: CFLAGS += -g -O0 -fsanitize=address,undefined -fno-omit-frame-pointer
debug: LDFLAGS += -fsanitize=address,undefined -fno-omit-frame-pointer
debug: clean $(BIN)

release: CFLAGS += -O2 -DNDEBUG
release: clean $(BIN)

clean:
	rm -f $(OBJ) $(DEP) $(BIN)

# if sensor.h changes, every .c that includes it is recompiled
-include $(DEP)

.PHONY: all clean debug release
