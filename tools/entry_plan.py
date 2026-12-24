# Egg Island Tri - Copyright (C) 2026 DavLink
# SPDX-License-Identifier: GPL-3.0-or-later
"""VERIFIED entry points for dis6502/recomp (see notes/subsystems/bank_layout.md)."""
def entry_plan(banks):
    w = lambda b, base, a: banks[b][a - base] | banks[b][a - base + 1] << 8
    def jmp_table(b, base, at):
        r, a = [], at
        while banks[b][a - base] == 0x4C: r.append(a); a += 3
        return r
    f = [w(15, 0xE000, v) for v in (0xFFFA, 0xFFFC, 0xFFFE)] + jmp_table(15, 0xE000, 0xFF60)
    e = jmp_table(14, 0xC000, 0xC006) + [w(14, 0xC000, a) for a in range(0xCB0E, 0xCBCE, 2)]
    plan = {15: (0xE000, f), 14: (0xC000, sorted(set(e)))}
    for b in (10, 11, 12, 13): plan[b] = (0xA000, jmp_table(b, 0xA000, 0xA006))
    # bank 0C: opcode table of the object script interpreter ($B604: LDA $A017,Y), 104 entries
    plan[12] = (0xA000, sorted(set(plan[12][1]) | {w(12, 0xA000, a) for a in range(0xA017, 0xA0E7, 2)}))
    # entry points observed at runtime (verified by tracing): tools/extra_entries.txt
    import os
    ex = os.path.join(os.path.dirname(os.path.abspath(__file__)), "extra_entries.txt")
    for line in (open(ex) if os.path.exists(ex) else []):
        f = line.split("#", 1)[0].split()
        if len(f) == 2:
            b, a = int(f[0], 16), int(f[1], 16)
            plan[b] = (plan[b][0], sorted(set(plan[b][1]) | {a}))
    return plan
