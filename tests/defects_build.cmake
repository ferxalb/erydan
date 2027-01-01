# Defects of the parts that building Erydan is made of (included from
# tests/defects.cmake).
# The writer of Mach-O objects in Erydan, which `macho_parts` holds against the
# one in C.
set(f tooling/erydan/macho_object.ery)
plant(${f} "13 << 16, 4)
    p = put_le(out, p, 13 << 16" "14 << 16, 4)
    p = put_le(out, p, 13 << 16")
plant(${f} "0x2d000000 | symbol" "0x2c000000 | symbol")
plant(${f} "wrapping_sub(wrapping_sub(to, place), 4)" "wrapping_sub(to, place)")
plant(${f} "place > text - 4 || symbol >= symbols" "place > text - 4")
# The multipliers in Erydan, which `reciprocal` holds against those in C.
set(f tooling/erydan/multiplier.ery)
plant(${f} "if top != 0 || r >= d {" "if r >= d {")
plant(${f} "if d - down.rest <= (1 << power) {" "if d - down.rest < (1 << power) {")
plant(${f} "wrapping_add(down.value, down.value) | 1" "wrapping_add(down.value, down.value)")
plant(${f} "if (d >> (bits - 1)) > 1 { return 4 }" "")
# The scan for registers in Erydan, which `scan` holds against the one in C.
set(f compiler/backend/native/scan.c)
plant(${f} "w->calls[high] != w->calls[low]" "false")
set(f tooling/erydan/registers.ery)
plant(${f} "high > low && calls[high] != calls[low]" "false")
plant(${f} "cast(u64, holds[4 * reg + 2]) < from {" "cast(u64, holds[4 * reg + 2]) <= from {")
plant(${f} "its_weight * time < weight * its_time" "its_weight < weight")
plant(${f} "if holds[at] != 0 && (!across || is_kept(registers, reg)) {" "if holds[at] != 0 {")
plant(${f} "        if p > 0 && p < 32 && is_vacant(registers, holds, p - 1, across) { return p - 1 }\n" "")
plant(${f} "v >= len(place) || to < from ||" "v >= len(place) ||")
# What tooling/build asks its planner, which only a host that has it shows.
set(needs Darwin)
set(f tooling/erydan/plan.ery)
plant(${f} "if mark[need] == 1 { return n + 1 + need }" "")
plant(${f} "if then[i] != now[i] { return 4 }" "")
plant(${f} "if dirty[cast(u64, deps[at])] != 0 { dirty[node] = 2 }" "dirty[node] = 2")
set(needs "")
