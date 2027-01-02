/* C backend parity for bounded snapshot store publication (ADR 038,
   EryIR 15). Control flow uses goto only, with every check before the
   operation. On macOS a commit asks the drive to flush its cache, which fsync
   does not, and fsync stands in only where a file system has no such call. */
#include "backend/c/emitter.h"
void store_functions(FILE *out, Reach r) {
  if (!r.store_read && !r.store_commit)
    return;
  fprintf(out,
          "static int ery_store_fd=-1;\n"
          "static void ery_store_open(void){\n"
          "const char *d=getenv(\"ERYDAN_STORE_DIR\");\n"
          "int fd;\n"
          "if(!d||!d[0])return;\n"
          "again:;\n"
          "fd=open(d,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);\n"
          "if(fd<0&&errno==EINTR)goto again;\n"
          "ery_store_fd=fd;\n"
          "}\n");
  if (r.store_read) {
    fprintf(out,
            "static uint64_t ery_store_read(uint8_t *p,uint64_t n){\n"
            "int fd;\n"
            "uint64_t done=0,why=%d;\n"
            "uint8_t past;\n"
            "struct stat st;\n"
            "ssize_t r;\n"
            "if(ery_store_fd<0)return UINT64_C(%" PRIu64 ");\n"
            "open_again:;\n"
            "fd=openat(ery_store_fd,\"snapshot.ery\","
            "O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_NOCTTY|O_CLOEXEC);\n"
            "if(fd<0&&errno==EINTR)goto open_again;\n"
            "if(fd<0)return (uint64_t)(errno==ENOENT?%d:"
            "errno==ELOOP||errno==ENXIO?%d:%d)<<%d;\n"
            "if(fstat(fd,&st)!=0){why=%d;goto out;}\n"
            "if(!S_ISREG(st.st_mode)){why=%d;goto out;}\n"
            "read_again:;\n"
            "r=done<n?read(fd,p+done,(size_t)(n-done)):read(fd,&past,1);\n"
            "if(r<0&&errno==EINTR)goto read_again;\n"
            "if(r<0){why=%d;goto out;}\n"
            "if(r==0){why=%d;goto out;}\n"
            "if(done==n){why=%d;goto out;}\n"
            "done+=(uint64_t)r;\n"
            "goto read_again;\n"
            "out:;\n"
            "if(close(fd)!=0&&why==%d){why=%d;done=0;}\n"
            "return why<<%d|done;\n"
            "}\n",
            STORE_FAILED, (uint64_t)STORE_FAILED << OUTCOME_SHIFT,
            STORE_MISSING, STORE_INVALID, STORE_FAILED, OUTCOME_SHIFT,
            STORE_FAILED, STORE_INVALID, STORE_FAILED, STORE_OK, STORE_SMALL,
            STORE_OK, STORE_FAILED, OUTCOME_SHIFT);
  }
  if (r.store_commit) {
    fprintf(out,
            "static uint64_t ery_store_u64(const uint8_t *p,uint64_t at){\n"
            "uint64_t v=0,k=0;\n"
            "next:;\n"
            "v|=(uint64_t)p[at+k]<<(k*8);\n"
            "if(++k<8)goto next;\n"
            "return v;\n"
            "}\n"
            "static int ery_store_hdr(const uint8_t *p,uint64_t n,"
            "uint64_t *gen){\n"
            "uint64_t slots,room,g,payload,stride;\n"
            "if(n<32||ery_store_u64(p,0)!=UINT64_C(0x00023150414e5345))"
            "return 0;\n"
            "slots=ery_store_u64(p,8);\n"
            "room=ery_store_u64(p,16);\n"
            "g=ery_store_u64(p,24);\n"
            "payload=n-32;\n"
            "if(!slots||!room||!g||payload<16||room>payload-16)return 0;\n"
            "stride=16+room;\n"
            "if(payload/stride!=slots||payload%%stride!=0)return 0;\n"
            "*gen=g;\n"
            "return 1;\n"
            "}\n"
            "static int ery_store_settled(int fd){\n"
            "#ifdef F_FULLFSYNC\n"
            "if(fcntl(fd,F_FULLFSYNC)==0)return 1;\n"
            "if(errno!=ENOTSUP&&errno!=ENOTTY&&errno!=EINVAL)return 0;\n"
            "#endif\n"
            "return fsync(fd)==0;\n"
            "}\n"
            "static uint64_t ery_store_commit(uint64_t exp,const uint8_t *p,"
            "uint64_t n){\n"
            "uint64_t prop=0,cur=0,done=0,got=0,why=%d;\n"
            "int lock_fd=-1,live_fd=-1,tmp_fd=-1,rc,made=0,moved=0;\n"
            "struct stat st;\n"
            "uint8_t hdr[32];\n"
            "ssize_t r;\n"
            "#ifdef __APPLE__\n"
            "int tries=0;\n"
            "#endif\n"
            "if(exp==UINT64_MAX||!ery_store_hdr(p,n,&prop)||prop!=exp+1)"
            "return UINT64_C(%" PRIu64 ");\n"
            "if(ery_store_fd<0)return UINT64_C(%" PRIu64 ");\n"
            "lock_open:;\n"
            "lock_fd=openat(ery_store_fd,\"snapshot.lock\","
            "O_WRONLY|O_CREAT|O_NOFOLLOW|O_NONBLOCK|O_NOCTTY|O_CLOEXEC,0600);\n"
            "if(lock_fd<0&&errno==EINTR)goto lock_open;\n"
            "#ifdef __APPLE__\n"
            "if(lock_fd<0&&errno==ENOENT&&++tries<8)goto lock_open;\n"
            "#endif\n"
            "if(lock_fd<0)return (uint64_t)(errno==ELOOP||errno==ENXIO?%d:%d)"
            "<<%d;\n"
            "if(fstat(lock_fd,&st)!=0){why=%d;goto out;}\n"
            "if(!S_ISREG(st.st_mode)){why=%d;goto out;}\n"
            "lock_try:;\n"
            "rc=flock(lock_fd,LOCK_EX|LOCK_NB);\n"
            "if(rc!=0&&errno==EINTR)goto lock_try;\n"
            "if(rc!=0){why=(errno==EWOULDBLOCK||errno==EAGAIN)?%d:%d;goto out;}\n"
            "live_open:;\n"
            "live_fd=openat(ery_store_fd,\"snapshot.ery\","
            "O_RDONLY|O_NOFOLLOW|O_NONBLOCK|O_NOCTTY|O_CLOEXEC);\n"
            "if(live_fd<0&&errno==EINTR)goto live_open;\n"
            "if(live_fd<0){\n"
            "if(errno==ENOENT){cur=0;goto check_gen;}\n"
            "why=(errno==ELOOP||errno==ENXIO)?%d:%d;goto out;\n"
            "}\n"
            "if(fstat(live_fd,&st)!=0){why=%d;goto out;}\n"
            "if(!S_ISREG(st.st_mode)||st.st_size<32){why=%d;goto out;}\n"
            "live_read:;\n"
            "if(got==32)goto live_done;\n"
            "r=read(live_fd,hdr+got,(size_t)(32-got));\n"
            "if(r<0&&errno==EINTR)goto live_read;\n"
            "if(r<0){why=%d;goto out;}\n"
            "if(r==0){why=%d;goto out;}\n"
            "got+=(uint64_t)r;\n"
            "goto live_read;\n"
            "live_done:;\n"
            "rc=close(live_fd);live_fd=-1;\n"
            "if(rc!=0){why=%d;goto out;}\n"
            "if(!ery_store_hdr(hdr,(uint64_t)st.st_size,&cur))"
            "{why=%d;goto out;}\n"
            "check_gen:;\n"
            "if(cur!=exp){why=%d;goto out;}\n"
            "if(unlinkat(ery_store_fd,\"snapshot.tmp\",0)!=0&&errno!=ENOENT)"
            "{why=%d;goto out;}\n"
            "tmp_open:;\n"
            "tmp_fd=openat(ery_store_fd,\"snapshot.tmp\","
            "O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_NONBLOCK|O_NOCTTY|O_CLOEXEC,"
            "0600);\n"
            "if(tmp_fd<0&&errno==EINTR)goto tmp_open;\n"
            "if(tmp_fd<0){why=%d;goto out;}\n"
            "made=1;\n"
            "tmp_write:;\n"
            "if(done==n)goto tmp_sync;\n"
            "r=write(tmp_fd,p+done,(size_t)(n-done));\n"
            "if(r<0&&errno==EINTR)goto tmp_write;\n"
            "if(r<=0){why=%d;goto out;}\n"
            "done+=(uint64_t)r;\n"
            "goto tmp_write;\n"
            "tmp_sync:;\n"
            "if(!ery_store_settled(tmp_fd)){why=%d;goto out;}\n"
            "rc=close(tmp_fd);tmp_fd=-1;\n"
            "if(rc!=0){why=%d;goto out;}\n"
            "if(renameat(ery_store_fd,\"snapshot.tmp\","
            "ery_store_fd,\"snapshot.ery\")!=0){why=%d;goto out;}\n"
            "moved=1;\n"
            "if(!ery_store_settled(ery_store_fd)){why=%d;goto out;}\n"
            "why=%d;\n"
            "out:;\n"
            "if(live_fd>=0)(void)close(live_fd);\n"
            "if(tmp_fd>=0)(void)close(tmp_fd);\n"
            "if(made&&!moved)(void)unlinkat(ery_store_fd,\"snapshot.tmp\",0);\n"
            "if(lock_fd>=0&&close(lock_fd)!=0&&moved&&why==%d)why=%d;\n"
            "return why<<%d|(why==%d?n:0);\n"
            "}\n",
            STORE_FAILED, (uint64_t)STORE_INVALID << OUTCOME_SHIFT,
            (uint64_t)STORE_FAILED << OUTCOME_SHIFT, STORE_INVALID,
            STORE_FAILED, OUTCOME_SHIFT, STORE_FAILED, STORE_INVALID,
            STORE_BUSY, STORE_FAILED, STORE_INVALID, STORE_FAILED, STORE_FAILED,
            STORE_INVALID, STORE_FAILED, STORE_INVALID, STORE_FAILED,
            STORE_INVALID, STORE_CONFLICT, STORE_FAILED, STORE_FAILED,
            STORE_FAILED, STORE_FAILED, STORE_FAILED, STORE_FAILED,
            STORE_UNKNOWN_COMMIT, STORE_OK, STORE_OK, STORE_UNKNOWN_COMMIT,
            OUTCOME_SHIFT, STORE_OK);
  }
}
void store_operation(const Unit *u, const Inst *i, unsigned j) {
  const unsigned a = i->arg[0], b = i->arg[1];
  if (uses_v(u, j))
    fprintf(u->out, "v%u=", j);
  if (i->op == STORE_READ)
    fprintf(u->out, "ery_store_read(p%u,n%u);\n", a, a);
  else
    fprintf(u->out, "ery_store_commit(v%u,p%u,n%u);\n", a, b, b);
}
