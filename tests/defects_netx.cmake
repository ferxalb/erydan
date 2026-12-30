# Defects of std::netx, and of native programs with it on Linux. Included by
# defects.cmake, which says what `plant` does.
#
# Native programs with std::netx on Linux: what the object may ask of a linker,
# what the linker may make of it, and which programs are taken.
set(f compiler/backend/check/runtimes.c)
plant(${f} "is_external_netx(ext) ? l->at >= t->entry" "is_external_netx(ext) ? false")
plant(${f} "t->system != OS_MACOS || l->at < t->entry" "l->at < t->entry")
set(f compiler/backend/check/object.c)
plant(${f} "outside_name[next]))
      next++;" "outside_name[next]))
      next += next < 8;")
plant(${f} "get(f, at + 4, 2) != 0x10 ||" "false ||")
plant(${f} "? l->target != LINK_EXTERNAL(external)" "? false")
plant(${f} "      if (get(f, at + 4, 1) != 0x12 || !get(f, at + 6, 2))
        return false;" "")
plant(${f} "return found == 1;
}
/* The names" "return found >= 1;
}
/* The names")
plant(${f} "(s.type > STRTAB && s.type != 7 && s.type != 8) ||" "")
plant(${f} "s.flags & HAS_THREADS)" "false)")
plant(${f} "stored > taken ||
        !mappable" "!mappable")
plant(${f} "written += flags & PT_RUNS ? 2 : 1;" "written += 1;")
plant(${f} "stacks += flags & PT_RUNS ? 2 : 1;" "stacks += 1;")
plant(${f} "running != 1 || written > 1 ||" "running != 1 ||")
plant(${f} "address < home || address - home >= length)" "address < home)")
plant(${f} "if (target < o->text.size)
        return false;" "")
plant(${f} "get(f, code + text + at, 4) != ((target - at - 4) & UINT32_MAX)" "false")
plant(${f} "!same(o, f, code + text, done, at)" "false")
plant(${f} "return same(o, f, code + text, done, o->text.size);" "return true;")
set(f compiler/backend/native/native.c)
plant(${f} "!without_names(program, e)" "false")
set(f compiler/backend/native/profile.c)
plant(${f} "reached[i->target] = true;" "reached[0] = true;")
set(f compiler/ir/streams.c)
plant(${f} "return dots == 3 && digits;" "return true;")
set(f runtime/netx/netx_linux.c)
plant(${f} "to[n < room ? n : room - 1] = 0;" "to[n < room ? n : room] = 0;")
plant(${f} "(digits && !value)" "false")
plant(${f} "if (++digits > 4)" "if (++digits > 5)")
plant(${f} "gap == 17 ? n != 16 : n == 16" "gap == 17 && n != 16")
plant(${f} ".sa_flags = SA_RESTART" ".sa_flags = (int)SA_RESETHAND")
plant(${f} "(had < n ? had : n) - NX_FRONT" "0")
# A handle belongs to one socket only, and the table moves when it grows.
set(f runtime/netx/netx_core.c)
plant(${f} "s->gen++;" "s->gen = 1;")
plant(${f} " && nx_tab[i].gen < NX_LAST_GEN" "")
plant(${f} "const bool with_tls = ls->listen_tls || (flags & 1);
  NxSock *cs = nx_alloc_slot();" "NxSock *cs = nx_alloc_slot();
  const bool with_tls = ls->listen_tls || (flags & 1);")
set(f compiler/backend/c/netx.c)
plant(${f} "&&eryx_tab[i].gen<0xfffffu" "")
set(f interpreter/netx.c)
plant(${f} "said.outcome == NET_AGAIN ? netx_check_count(said, 0)" "false ? netx_check_count(said, 0)")
