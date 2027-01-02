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
# What the program has in memory and is not mapped, or not as it is needed.
plant(${f} "|| !all_mapped(f))" "|| !(all_mapped(f) || f))")
plant(${f} "(get(f, at + 4, 4) & needs) == needs" "needs")
plant(${f} "from <= held && s.size <= held - from" "from <= held")
plant(${f} "s.offset - offset == from" "true")
# Where the driver looks for the runtime.
set(f driver/posix.c)
plant(${f} "NETX_LIBDIR \"/\" NETX_ARCHIVE" "\"../lib/erydan/\" NETX_ARCHIVE")
set(f compiler/backend/native/native.c)
plant(${f} "!without_tls(program, e)" "false")
set(f compiler/backend/native/profile.c)
plant(${f} "reached[i->target] = true;" "reached[0] = true;")
set(f compiler/ir/streams.c)
plant(${f} "!(i->value & FLAG_TLS)" "true")
plant(${f} "if (by == UNKNOWN)" "if (by == UNKNOWN && false)")
plant(${f} "flags[k] |= (uint16_t)by;" "")
# Names of hosts. An answer counts only for the question that was sent, a name in
# it ends, and nothing is read behind the last byte.
set(f tooling/erydan/resolver.ery)
plant(${f} "b[0] != sent[0] || b[1] != sent[1]" "b[0] != sent[0]")
plant(${f} "if !same_text(b[12..n], sent[12..n]) { return ignored() }" "")
plant(${f} "if b[2] & 0xf8u8 != 0x80u8 ||" "if")
plant(${f} "two(b, head + 2) == 1 && same_name(b, at, name)" "two(b, head + 2) == 1")
plant(${f} "two(b, head + 2) == 1 && same_name" "same_name")
plant(${f} "what == kind && bytes == size" "what == kind")
plant(${f} "if to >= at { return nowhere() }" "if to > at { return at }")
plant(${f} "if data + bytes > len(b) { return trouble() }" "")
plant(${f} "head == nowhere() || head + 10 > len(b)" "head == nowhere()")
plant(${f} "if b[2] & 2u8 != 0u8 { return cut_short() }" "")
plant(${f} "what == 5 && alias == nowhere()" "what == 5 && alias != nowhere()")
plant(${f} "size == 63 { return 0 }" "size == 64 { return 0 }")
plant(${f} "n > 253 ||" "n > 254 ||")
plant(${f} " && past(b, data) == data + bytes" "")
plant(${f} "if domain { w = 0 }" "")
plant(${f} "if domain || same_text" "if same_text")
plant(${f} "if scope(source) != scope(to) { r = 1 << 17 }" "")
plant(${f} "if policy(source) & 255 != p & 255 { r = r | (1 << 16) }" "")
plant(${f} "((255 - (p >> 8)) << 8) |" "")
plant(${f} "if head & 0xfe00 == 0xfc00 { return (3 << 8) | 13 }" "")
set(f runtime/netx/netx_names.c)
plant(${f} "(size == kinds[0].size || size == kinds[1].size)" "true")
plant(${f} "if (!f.count && is_local(host)) {" "if (false) {")
plant(${f} "if (nx_interrupted())
      return -1;" "")
plant(${f} "f->deadline && f->deadline < until" "false")
plant(${f} "waits(&q[1 - k]) ? at + left / 2 : until" "at")
plant(${f} "skips = 1;" "")
plant(${f} "while (n && config[n - 1] != '\\n')" "while (false)")
plant(${f} "if (f->count == NX_MAX_ADDRS)
    return;" "")
plant(${f} "while (more && whole && window[whole - 1] != '\\n')" "while (false)")
plant(${f} "if (fd < 0)
    return UINT64_MAX;" "if (fd < 0)
    return 0;")
plant(${f} "rank[at - 1] > r" "rank[at - 1] < r")
plant(${f} "(left / 2 < GRACE ? left / 2 : GRACE)" "left")
plant(${f} "found(&q[0]) || found(&q[1]) || (!waits" "(!waits")
plant(${f} "(!waits(&q[k]) || q[k].failed)" "!waits(&q[k])")
plant(${f} "sin6_scope_id = zone" "sin6_scope_id = 0")
plant(${f} "size != 16 || !zone" "size != 16")
set(f runtime/netx/netx_linux.c)
plant(${f} "to[n < room ? n : room - 1] = 0;" "to[n < room ? n : room] = 0;")
plant(${f} "(digits && !value)" "false")
# Only a build that does not optimize asks for it by name.
plant(${f} "uint32_t(htonl)(uint32_t v) {
  return v << 24 | (v & 0xff00) << 8 | (v >> 8 & 0xff00) | v >> 24;
}" "#ifdef __OPTIMIZE__
uint32_t(htonl)(uint32_t v) {
  return v << 24 | (v & 0xff00) << 8 | (v >> 8 & 0xff00) | v >> 24;
}
#endif")
plant(${f} "return (uint16_t)(v << 8 | v >> 8); }
uint32_t" "return v; }
uint32_t")
plant(${f} "if (++digits > 4)" "if (++digits > 5)")
plant(${f} "gap == 17 ? n != 16 : n == 16" "gap == 17 && n != 16")
plant(${f} "if (run > longest)" "if (run >= longest)")
plant(${f} "(longest == 5 && part[5] == 0xffff)" "longest == 5")
plant(${f} "(uintptr_t)to - (uintptr_t)from >= n" "true")
plant(${f} ".sa_flags = SA_RESTART" ".sa_flags = (int)SA_RESETHAND")
plant(${f} "(had < n ? had : n) - NX_FRONT" "0")
# A handle belongs to one socket only, and the table moves when it grows.
set(f runtime/netx/netx_core.c)
plant(${f} "s->gen++;" "s->gen = 1;")
plant(${f} " && nx_tab[i].gen < NETX_LAST_GENERATION" "")
plant(${f} "nx_tab[i].gen < NETX_LAST_GENERATION" "nx_tab[i].gen <= NETX_LAST_GENERATION")
plant(${f} "const bool with_tls = ls->listen_tls || (flags & 1);
  NxSock *cs = nx_alloc_slot();" "NxSock *cs = nx_alloc_slot();
  const bool with_tls = ls->listen_tls || (flags & 1);")
set(f compiler/backend/c/netx.c)
plant(${f} "&&eryx_tab[i].gen<ERYX_LAST_GEN" "")
plant(${f} "eryx_tab[i].gen<ERYX_LAST_GEN" "eryx_tab[i].gen<=ERYX_LAST_GEN")
set(f interpreter/netx.c)
plant(${f} "said.outcome == NET_AGAIN ? netx_check_count(said, 0)" "false ? netx_check_count(said, 0)")
# A wait for one socket that does not hear of cancel_all or a signal, in both runtimes.
set(f runtime/netx/netx_one.c)
plant(${f} "if (s->cancelled || nx_interrupted())" "if (s->cancelled)")
set(f compiler/backend/c/netx.c)
plant(${f} "if(s->cancelled||eryx_stop_flag||eryx_cancel_flag)" "if(s->cancelled)")
# A server that takes more bits for a place than a handle has.
set(f examples/backend/api.ery)
plant(${f} "{ handle & 4095 }" "{ handle & 0xffff }")
# The write limit and what the kernel calls writable have to be one measure.
set(f runtime/netx/netx_core.c)
plant(${f} "#define NX_UNSENT 0x894BUL" "#define NX_UNSENT 0x5411UL")
# The server of the edition: a body that nobody reads, whole or in chunks, more
# responses than fit together, no free place, and a handler that takes long.
set(f compiler/std/serve.ery)
plant(${f} "state[22] != 0 || used > have" "state[22] != 0")
plant(${f} "state[22] != 0 || used > have" "used > have")
plant(${f} "(flags & 32) != 0 && state[21] == 0" "false")
plant(${f} "+ 512 > state[4] - had" "+ 512 > state[4]")
plant(${f} "    if state[at + 3] > 0 {
        let to =" "    if false {
        let to =")
plant(${f} "{ let begun = proceed(state, input, output, place, false) }
    }
    pauses(state)" "{ let begun = proceed(state, input, output, place, false) }
    }")
plant(${f} "state[at + 5] + passed - 200000000" "state[at + 5]")
# And the time of a connection after its stream, which begins when the server is
# back to wait.
plant(${f} "(state[at + 9] & 64) != 0" "false")
plant(${f} "                state[at + 5] = state[14] + stay\n" "")
# With TLS: the errors of another connection, and bytes that came with others.
set(f compiler/backend/c/netx_tls.c)
plant(${f} "ERR_clear_error();r=SSL_read(" "r=SSL_read(")
plant(${f} "SSL_has_pending((const SSL *)s->ssl)" "0")
# The memory for a stream, and responses that wait before that of its handler.
set(f compiler/std/serve.ery)
plant(${f} "if tail_n > spare {" "if false {")
plant(${f} "(960000 - both) / pair" "(960000 - server.output) / pair")
plant(${f} "let pair = both + pair_words()" "let pair = both")
plant(${f} "state[at + 6] = 9" "state[at + 6] = 0")
plant(${f} "    if !watches(state[at], netx::watch_read()) {
        drop_place(state, place)
        return
    }
    state[at + 7] = netx::watch_read()
" "")
# A new request on the same socket must start with fresh parser state.
plant(${f} "    c[9] = c[9] & 0xffffffffffffffd7\n" "")
# A permanent event error must end the worker even if no socket is ready.
plant(${f} "                    failed(state, b\"server event wait failed\\n\")\n                    return false" "                    state[7] = 0")
# A change of what a socket is watched for that the system refuses, and one that
# is not needed.
plant(${f} "if !watches(c[0], want) { return false }" "let ignored = watches(c[0], want)")
plant(${f} "    if c[7] == want { return true }\n" "")
plant(${f} "if watches(state[1], netx::watch_read()) {" "if watches(state[1], netx::watch_read()) || true {")
plant(${f} "if watches(state[1], netx::watch_none()) {" "if watches(state[1], netx::watch_none()) || true {")
plant(${f} "if state[31] == 0 { listens(state) }" "listens(state)")
plant(${f} "            else { clear_place(state, p) }\n" "")
plant(${f} "if !watch(c, netx::watch_none()) {" "if !watch(c, netx::watch_none()) && false {")
plant(${f} "if !watches(state[1], netx::watch_none()) {" "if !watches(state[1], netx::watch_none()) && false {")
plant(${f} "if !watches(state[at], netx::watch_read()) {" "if !watches(state[at], netx::watch_read()) && false {")
plant(${f} "if state[9] == 0 && state[31] >= most_refusals() {" "if false {")
# What a streaming handler leaves for the next wait.
plant(${f} "    state[23] = 1\n" "")
# What could not be sent ends the connection, and nothing follows it.
plant(${f} "site::stream_get_u64(data, 7) | 40" "site::stream_get_u64(data, 7)")
# A client of HTTP/1.0 is told of the end, and gets no chunks.
plant(${f} "    if req.minor == 0 { r[5] = 2 }\n" "")
plant(${f} "    if state[21] == 2 { flags = flags | 256 }\n" "")
# A client that waits to be told before it sends its body.
set(f compiler/std/serve.ery)
plant(${f} "whole && c[2] == req.head && (long" "whole && (long")
plant(${f} "&& c[9] & 32 == 0" "")
plant(${f} "0xffffffffffffffd7" "0xfffffffffffffff7")
plant(${f} "    state[at + 9] = state[at + 9] & 0xffffffffffffffdf\n" "")
plant(${f} "    if (site::stream_get_u64(data, 7) & 4) != 0 { return true }\n    let mut line" "    let mut line")
set(f compiler/std/http.ery)
plant(${f} "    if req.minor == 0 { return false }\n" "")
# What a client writes may not end its own head or frame the request twice, and
# a body without a length leaves no connection to use again.
set(f compiler/std/client.ery)
plant(${f} "\n        || !valid_fields(extra)" "")
plant(${f} "        if is_owned(extra[from..i]) { return false }\n" "")
plant(${f} " || extra[i] != '\\r' || extra[i + 1] != '\\n' { return false }\n        i" " { return false }\n        i")
plant(${f} " else if p.status == Status::Ok && !chunked && !has_length { close = true }" "")
