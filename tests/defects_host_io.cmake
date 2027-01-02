# The standard streams: who may name them, what they reach, and that a read is a
# store to all of it.
set(f compiler/ir/rules.c)
plant(${f} "r < at && p->ins[r].op == PARAM && p->ins[r].elem == U8 &&" "r < at && p->ins[r].op == PARAM &&")
plant(${f} "r < at && p->ins[r].op == PARAM && p->ins[r].elem == U8 &&" "r < at && p->ins[r].elem == U8 &&")
plant(${f} "(i->op != READ_IN && p->ins[r].type == VIEW)" "p->ins[r].type == VIEW")
plant(${f} "&& !i->elem && !i->target && local(f, r) &&
         r < at" "&& !i->elem && local(f, r) &&
         r < at")
set(f compiler/ir/flow.c)
plant(${f} "/* The host may write every element. */
    written(o, set + o->facts, o->root[i->arg[0]]);
    break;" "break;")
set(f compiler/frontend/expr.c)
plant(${f} "if (!op && p->library)" "if (!op)")
set(f interpreter/host.c)
plant(${f} "moved > n ||" "")
plant(${f} "(!moved && i->op != READ_IN)" "false")
plant(${f} "if (n) {" "if (true) {")
plant(${f} "n / 8 + (n % 8 != 0)" "n / 8")
set(f interpreter/eval.c)
plant(${f} "if (!run->host && uses_streams(program))" "if (false)")
set(f compiler/std/io.ery)
plant(${f} "write(bytes[done..])" "write(bytes)")
plant(${f} "moved == 0 && len(bytes) > 0" "moved == 0")
set(f compiler/backend/c/runtime.c)
plant(${f} "return r<0&&errno==EPIPE?UINT64_MAX:UINT64_MAX-1" "return UINT64_MAX-1")
set(f compiler/backend/c/emit.c)
plant(${f} "return r>%d?%d:(int)r" "return r>=%d?%d:(int)r")
plant(${f} "signal(SIGPIPE,SIG_IGN);" "")
set(f compiler/backend/check/storage.c)
plant(${f} "(i->op == READ_IN || bytes->type != VIEW)" "bytes->type != VIEW")
plant(${f} "bytes->op != PARAM || bytes->elem != U8 ||" "bytes->op != PARAM ||")
plant(${f} "i->n != 1 || reg < w->f->first || reg >= at ||" "reg < w->f->first || reg >= at ||")
plant(${f} "w->reg[R_DI] != where || w->reg[R_SI] != length" "w->reg[R_DI] != where")
plant(${f} "w->reg[R_DI] != where || w->reg[R_SI] != length" "w->reg[R_SI] != length")
plant(${f} "i->op == READ_IN ? ROUTINE_READ" "i->op == READ_IN ? ROUTINE_WRITE")
plant(${f} "if (i->op == READ_IN)
    changed(w, reg, 0);" "")
set(f compiler/backend/check/runtimes.c)
plant(${f} "runtime->mode != t->mode" "false")
set(f compiler/backend/native/x64/storage.c)
plant(${f} "i->op == WRITE_OUT ? ROUTINE_WRITE" "i->op != READ_IN ? ROUTINE_WRITE")


# Arguments and files: who may name them, what they reach, that both kinds of
# read are stores, what a name is, that nothing runs without permission, and what
# is done with the answers of a host.
set(f compiler/ir/rules.c)
plant(${f} "p->ins[r].elem == U8 &&
         (p->ins[r].type == LOAN || (!written" "(p->ins[r].type == LOAN || (!written")
plant(${f} "local(f, r) && r < at && p->ins[r].op == PARAM &&" "local(f, r) && r < at &&")
plant(${f} "(!written && p->ins[r].type == VIEW)" "written || p->ins[r].type == VIEW")
plant(${f} "if (i->type != U64 || i->elem || i->target)
    return false;
  switch (i->op) {
  case ARG_COUNT:" "if (i->type != U64)
    return false;
  switch (i->op) {
  case ARG_COUNT:")
plant(${f} "case ARG_COUNT:
    return !i->n;" "case ARG_COUNT:
    return true;")
plant(${f} "case ARG_GET:
    return i->n == 2 && reg(p, f, i->arg[0], U64) &&" "case ARG_GET:
    return i->n == 2 &&")
plant(${f} "case READ_FILE:
    return i->n == 2 && i->arg[0] != i->arg[1] &&" "case READ_FILE:
    return i->n == 2 &&")
set(f compiler/ir/flow.c)
plant(${f} "/* The same for the bytes of an argument or a file. */
    written(o, set + o->facts, o->root[i->arg[1]]);" "")
plant(${f} "  case ARG_GET:
  case READ_FILE:
" "  case ARG_GET:
")
set(f compiler/ir/streams.c)
plant(${f} "{ARG_COUNT, ARG_GET}" "{ARG_GET, ARG_GET}")
plant(${f} "[EFFECT_READ_FILE] = {READ_FILE, READ_FILE}" "[EFFECT_READ_FILE] = {READ_FILE, CREATE_FILE}")
set(f compiler/frontend/link.c)
plant(${f} "if (any && all > MODULES)" "if (any && all > 2 * MODULES)")
plant(${f} "wanted[i - f->given] ? done++ : NOT_A_MODULE" "wanted[i - f->given] || true ? done++ : NOT_A_MODULE")
set(f interpreter/access.c)
plant(${f} "index >= a->count" "index > a->count")
plant(${f} "from->n > ARGUMENT_BYTES" "from->n >= ARGUMENT_BYTES")
plant(${f} "from->n > to->n" "from->n >= to->n")
plant(${f} "outcome(OUTCOME_SMALL, from->n)" "outcome(OUTCOME_SMALL, to->n)")
plant(${f} "!path->n || path->n > FILE_NAME_BYTES" "path->n > FILE_NAME_BYTES")
plant(${f} "!path->n || path->n > FILE_NAME_BYTES" "!path->n || path->n >= FILE_NAME_BYTES")
plant(${f} "!s[k] || s[k] == '/'" "s[k] == '/'")
plant(${f} "!s[k] || s[k] == '/'" "!s[k]")
plant(${f} "strcmp(name, \".\") && strcmp(name, \"..\")" "strcmp(name, \".\")")
plant(${f} "strcmp(name, \".\") && strcmp(name, \"..\")" "strcmp(name, \"..\")")
plant(${f} "creates ? said->count == n : said->count <= n" "said->count <= n")
plant(${f} "!creates && said->count == n" "said->count == n")
plant(${f} "case OUTCOME_FAILED:
    return said->count <= n;" "case OUTCOME_FAILED:
    return true;")
plant(${f} "return creates && !said->count;" "return !said->count;")
plant(${f} "sound(&said, creates, n) ?" "sound(&said, creates, n) || true ?")
plant(${f} "!pay(m, path->n, i->at) || " "")
plant(${f} " || !pay(m, bytes->n, i->at)" "")
set(f interpreter/eval.c)
plant(${f} "if (!grants && uses_effect(program, EFFECT_ARGUMENTS))" "if (false)")
plant(${f} "!(grants && grants->files) &&" "!grants &&")
set(f compiler/std/text.ery)
plant(${f} "c < '0' || c > '9'" "c < '0'")
plant(${f} "c < '0' || c > '9'" "c < '/' || c > '9'")
plant(${f} "(0xffffffffffffffff - digit) / 10" "0xffffffffffffffff / 10")
plant(${f} "    if count > len(buffer) { return Digits { count: count, status: Status::Small } }
    rest = value" "    if count >= len(buffer) { return Digits { count: count, status: Status::Small } }
    rest = value")
plant(${f} "len(a) == len(b) && " "")
plant(${f} "if len(prefix) > len(bytes) { return false }" "if len(prefix) >= len(bytes) { return false }")
set(f compiler/std/fs.ery)
plant(${f} "moved & 0xffffffff" "moved & 0xffff")
# The files of the driver and of generated C.
set(f driver/files.c)
plant(${f} "flags | O_NOFOLLOW | " "flags | ")
plant(${f} "O_NONBLOCK | " "")
plant(${f} "O_CREAT | O_EXCL" "O_CREAT")
plant(${f} "while (fd < 0 && errno == EINTR);" "while (false);")
plant(${f} "else if (!S_ISREG(st.st_mode))" "else if (false)")
plant(${f} "if (close(fd) && said.outcome == OUTCOME_OK)" "if (close(fd))")
plant(${f} "said.outcome = OUTCOME_UNCLOSED;" "said.outcome = OUTCOME_OK;")
plant(${f} "said.outcome = OUTCOME_SMALL;" "break;")
plant(${f} "if (put < 0 && errno == EINTR)" "if (false)")
plant(${f} "said.count += (uint64_t)put;" "said.count = n;")
plant(${f} "if (fstat(fd, &st))
    said.outcome = OUTCOME_FAILED;" "if (fstat(fd, &st))
    return said;")
set(f driver/streams.c)
plant(${f} "if (least_version(p, sources) >= 7)" "if (false)")
set(f compiler/backend/c/access.c)
plant(${f} "\"k>=ery_count\"" "\"k>ery_count\"")
plant(${f} "\"m>n\"" "\"m>=n\"")
plant(${f} "p[k]==0||p[k]==47" "p[k]==0")
plant(${f} "||!strcmp(name,\\\"..\\\")" "")
plant(${f} "O_NOFOLLOW|O_NONBLOCK" "O_NONBLOCK")
plant(${f} "O_CREAT|O_EXCL" "O_CREAT")
plant(${f} "if(!S_ISREG(st.st_mode))" "if(0)")
plant(${f} "close(fd)!=0&&why==0" "close(fd)!=0")
plant(${f} "if(done==n)return ery_close(fd,%d,done);\\n\"
          \"done+=(uint64_t)r;" "if(done>n)return ery_close(fd,%d,done);\\n\"
          \"done+=(uint64_t)r;")
set(f compiler/backend/c/emit.c)
plant(${f} "argc>1?(uint64_t)argc-1:0" "(uint64_t)argc")
plant(${f} "signal(SIGXFSZ,SIG_IGN);" "")
# What an application may be built or run with. The words are read in Erydan now,
# so the first is the same defect as the one in defects_wasm.cmake.
plant(tooling/erydan/command.ery "to[2] == 1 || (to[3] == 0 && to[4] == 0 && to[15] == 0 && to[16] == 0 && to[17] == 0 && to[18] == 0)" "true")
set(f driver/act.c)
plant(${f} "if (b->out && !b->files &&" "if (false &&")
plant(${f} "r->files ? &working_directory : NULL" "&working_directory")
plant(${f} "         : b->files                    ? 4
" "")
# The witness of these operations, and that a runtime has no more than is asked.
set(f compiler/backend/check/storage.c)
plant(${f} "if (reg < w->f->first || reg >= at)
    return refuse(w, \"an access has no parameter\");" "if ((reg < w->f->first || reg >= at) && false)
    return refuse(w, \"an access has no parameter\");")
plant(${f} "bytes->elem != U8 || bytes->op != PARAM ||" "bytes->op != PARAM ||")
plant(${f} "(written || bytes->type != VIEW)" "((written && false) || bytes->type != VIEW)")
plant(${f} "i->type != U64 || i->n != (i->op == ARG_COUNT ? 0 : 2)" "i->type != U64")
plant(${f} "i->type != U64 || i->n != (i->op == ARG_COUNT ? 0 : 2)" "i->n != (i->op == ARG_COUNT ? 0 : 2)")
plant(${f} "if (writes && i->arg[0] == i->arg[1])" "if (false)")
plant(${f} "i->op == READ_FILE ? ROUTINE_READ_FILE : ROUTINE_CREATE_FILE;" "ROUTINE_READ_FILE;")
plant(${f} "k < n; k++)
    if (w->reg[into[k]] != asked[k])
      return refuse(w, \"an access" "k + 1 < n; k++)
    if (w->reg[into[k]] != asked[k])
      return refuse(w, \"an access")
plant(${f} "if (writes)
    changed(w, i->arg[1], 0);" "")
set(f compiler/backend/check/runtimes.c)
plant(${f} "!permitted(t->p, runtime))" "(!permitted(t->p, runtime) && false))")
plant(${f} "!runtime->routine[ROUTINE_COUNT] == !arguments &&" "(arguments || true) &&")
plant(${f} "!runtime->routine[ROUTINE_READ_FILE] == !files" "(files || true)")
plant(${f} "[ROUTINE_ARGUMENT] = 0x45e" "[ROUTINE_ARGUMENT] = 0x461")
set(f compiler/backend/native/carry.c)
plant(${f} "i->op != ARG_GET && i->op != READ_FILE" "true")
set(f compiler/backend/native/native.c)
plant(${f} "uses_effect(program, EFFECT_READ_FILE) ||" "")
set(f compiler/backend/native/x64/access.c)
plant(${f} "0x83, 0xf8, 0xef,                         /* cmp" "0x83, 0xf8, 0xee,                         /* cmp")

# Sockets.
set(f compiler/ir/rules.c)
plant(${f} "  case CLOCK:
    return !i->n;" "  case CLOCK:
    return true;")
plant(${f} "                 i->op != NET_READABLE && i->op != NET_WRITABLE);" "                 i->op != NET_READABLE && i->op != NET_WRITABLE && i->op != NET_WAIT);")
plant(${f} "                 i->op != NET_READABLE && i->op != NET_WRITABLE);" "                 false);")
plant(${f} "  case NET_RECEIVE:
    return i->n == 2 && i->arg[0] != i->arg[1] &&" "  case NET_RECEIVE:
    return i->n == 2 &&")
plant(${f} "  case NET_SEND:
    return i->n == 2 && bytes(p, f, at, i->arg[0], false) &&" "  case NET_SEND:
    return i->n == 2 &&")
plant(${f} "i->op == NET_CLOSE && i->n == 1 && bytes(p, f, at, i->arg[0], true)" "i->op == NET_CLOSE && i->n == 1 && bytes(p, f, at, i->arg[0], false)")
set(f compiler/ir/flow.c)
plant(${f} "  case NET_LISTEN:
" "")
plant(${f} "  case NET_WAIT:
" "")
plant(${f} "  case NET_RECEIVE:
" "")
plant(${f} "  case NET_CLOSE:
" "")
set(f compiler/backend/check/storage.c)
plant(${f} "{NET_WAIT, ROUTINE_WAIT, 2, true, 1}" "{NET_WAIT, ROUTINE_WAIT, 2, true, -1}")
plant(${f} "{NET_RECEIVE, ROUTINE_RECEIVE, 2, false, 1}" "{NET_RECEIVE, ROUTINE_RECEIVE, 2, false, -1}")
plant(${f} "{NET_CLOSE, ROUTINE_CLOSE, 1, false, 0}" "{NET_CLOSE, ROUTINE_CLOSE, 1, false, -1}")
plant(${f} "{NET_READABLE, ROUTINE_READABLE, 2, true, -1}" "{NET_READABLE, ROUTINE_WRITABLE, 2, true, -1}")
plant(${f} "if (i->type != U64 || i->n != known_as[k].operands)" "if (i->type != U64)")
plant(${f} "if (i->n == 2 && lent >= 0 && i->arg[0] == i->arg[1])" "if (false)")
plant(${f} "for (unsigned j = 0; j < n; j++)
    if (w->reg[into[j]] != asked[j])
      return refuse(w, \"a socket is" "for (unsigned j = 0; j + 1 < n; j++)
    if (w->reg[into[j]] != asked[j])
      return refuse(w, \"a socket is")
plant(${f} "if (lent >= 0)
    changed(w, i->arg[lent], 0);" "")
set(f compiler/backend/check/runtimes.c)
plant(${f} "!runtime->routine[ROUTINE_LISTEN] == !network" "(network || true)")
