// language: C, file: machswap2_bridge.h, target: iOS 11, clang
#ifndef MACHSWAP2_BRIDGE_H
#define MACHSWAP2_BRIDGE_H

#include <mach/mach.h>
#include <stdbool.h>
#include <stdint.h>

#include "post.h"
#include "tweaks.h"

/* Result handed back to Swift. All fields are meaningful only when success. */
typedef struct {
    mach_port_t tfp0;       /* kernel task port (hsp4) */
    uint64_t    kbase;      /* kernel image base as resolved by the exploit */
    uint32_t    uid;        /* getuid() after the run */
    bool        success;
    const char *error_msg;  /* static/malloc'd, do not free in Swift */
} ExploitResult;

/* Runs the vendored machswap2 backend against this kernel. */
ExploitResult machswap2_run(void);

/* Kernel read/write over tfp0. */
bool gtr_kread(mach_port_t tfp0, uint64_t addr, void *buf, size_t n);
bool gtr_kwrite(mach_port_t tfp0, uint64_t addr, const void *buf, size_t n);
uint32_t gtr_kread32(mach_port_t tfp0, uint64_t addr);
uint64_t gtr_kread64(mach_port_t tfp0, uint64_t addr);

/* Reads the Mach-O magic at kbase: the cheapest proof tfp0 is real. */
bool machswap2_validate_tfp0(mach_port_t tfp0, uint64_t kbase);

#endif
