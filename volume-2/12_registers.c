/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright (C) 2026 M. Gabriel Castiglia */
/* file: 12_registers.c - mapping a peripheral's registers with a struct.
   On a microcontroller the base would be a fixed address from the manual (for example
   0x40001000); here an array simulates it, so that it can run on a PC. */
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>

/* The manual's map of an imaginary UART: four 32-bit registers in a row. */
typedef struct {
    volatile uint32_t DATA;          /* 0x00: writing = transmitting one byte       */
    volatile uint32_t STATUS;        /* 0x04: status bits, changed by the device    */
    volatile uint32_t CONTROL;       /* 0x08: enables                               */
    volatile uint32_t DIVISOR;       /* 0x0C: clock divisor -> speed                */
} uart_regs_t;

/* The map must match the manual, or it must not compile. */
_Static_assert(offsetof(uart_regs_t, DIVISOR) == 0x0C, "DIVISOR goes at 0x0C");

#define STATUS_TX_READY  (1u << 5)   /* bit 5: another byte can be written          */
#define CONTROL_ENABLE   (1u << 0)   /* bit 0: peripheral on                        */
#define CONTROL_TX       (1u << 1)   /* bit 1: transmitter on                       */

static uint32_t simulated_memory[4];                 /* on the chip: not there      */
#define UART0 ((uart_regs_t *)simulated_memory)      /* on the chip: ((uart_regs_t *)0x40001000u) */

static void uart_init(uint32_t clock_hz, uint32_t baud)
{
    UART0->DIVISOR = clock_hz / (16u * baud);         /* typical manual formula      */
    UART0->CONTROL |= CONTROL_ENABLE | CONTROL_TX;    /* read, set bits, write       */
}

static void uart_send(uint8_t c)
{
    while ((UART0->STATUS & STATUS_TX_READY) == 0)    /* volatile: always read again */
        ;
    UART0->DATA = c;
}

int main(void)
{
    simulated_memory[1] = STATUS_TX_READY;            /* fake "transmitter ready"    */
    uart_init(48000000u, 115200u);
    uart_send('A');
    printf("DIVISOR=%u CONTROL=0x%x DATA=0x%02x\n", (unsigned)UART0->DIVISOR,
           (unsigned)UART0->CONTROL, (unsigned)UART0->DATA);
    return 0;
}
