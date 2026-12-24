/* Egg Island Tri - Copyright (C) 2026 DavLink
 * SPDX-License-Identifier: GPL-3.0-or-later */
/* Glue between the recompiled core (gen/) and the runtime. */
#include "nes.h"
void recomp_exec(NES *n, uint64_t until);
unsigned long long recomp_fallback_ram, recomp_fallback_rom;
uint32_t recomp_fb_count[16][0x8000];   /* PRG bank x (pc - $8000) */
void recomp_on_fallback(NES *n) {
    if (n->pc >= 0x8000) { recomp_fallback_rom++; recomp_fb_count[prg_bank_of(n, n->pc)][n->pc - 0x8000]++; }
    else recomp_fallback_ram++;
}
/* no hand-written routines yet: never called */
int hw_oracle(NES *n, void (*fn)(NES *), const char *name, int io_class, uint64_t until, uint16_t end_pc) { return 0; }
static void cpu_run_until_recomp(NES *n, uint64_t until) {
    while (n->cycles < until) {
        if (n->nmi_pending) { n->nmi_pending = 0; cpu_nmi(n); continue; }
        if (n->irq_pending && !(n->p & 0x04)) { cpu_irq(n); continue; }
        recomp_exec(n, until);
    }
}
void recomp_install(void) { cpu_run_until = cpu_run_until_recomp; }
