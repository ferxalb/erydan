/* The runtime of a native program that allocates: the entry, the trap routine
   and the buffers of regions and owners. Written once, as bytes, like the one
   in runtime.c, which says how text is written and the process ends.

   Its state is 304 bytes at the bottom of the stack, which r15 points to from
   the entry to the end. No function may name r15, so no function can reach it:
     +0   the arena, or 0 before the first buffer     +28  newest region buffer
     +8   live elements                               +32  open regions
     +16  live buffers     +20  records ever used     +40  for each open region,
     +24  newest free record                               +28 as it was
   Records are numbered from 0, and where one is named 0 means none and k + 1
   the record k. The arena is one mapping, a table of 4096 records of 16 bytes
   and then as many blocks of 1024 bytes:
     +0   the address of the elements, 0 for a free record
     +8   elements * 4 + the logarithm of their width
     +12  the next free record, or the region buffer before this one
   A buffer of at most 1024 bytes lies in the block of its record. There is one
   for each buffer that the budget allows, so blocks cannot run out before it. A
   larger one has a mapping of its own, whose first 16 bytes hold the number of
   its record.

   What a caller may rely on, for new and alloc with n in rdi, the logarithm of
   the width in esi and the two halves of a trap without its code in edx and
   ecx:
     - More than 1048576 - live elements, or 4096 live buffers, is trap 405, and
       a system that gives no memory trap 406. No count has changed by then.
     - Otherwise rax is the address of n elements, all 0, which overlap no other
       live buffer, no frame and not the state. An empty buffer has one too.
   drop takes such an address in rdi, once. leave drops the buffers made by
   alloc since the last enter, the newest first. All of them may change what any
   call may. The trap routine and the end of the program return every mapping
   first. State that contradicts itself, a release that is not of a live buffer
   or a buffer left when main returns stops the process at ud2.

   No witness reads these bytes. They are part of what is trusted, and the suite
   `runtime` follows them against what is said here. */
#include "backend/native/x64/x64.h"
static const unsigned char runtime[] = {
    /* entry: the stack pointer is at the argument count */
    0x31, 0xed,                               /* xor %ebp,%ebp */
    0x48, 0x83, 0xe4, 0xf0,                   /* and $0xfffffffffffffff0,%rsp */
    0x48, 0x81, 0xec, 0x30, 0x01, 0x00, 0x00, /* sub $0x130,%rsp */
    0x49, 0x89, 0xe7,                         /* mov %rsp,%r15 */
    0x48, 0x89, 0xe7,                         /* mov %rsp,%rdi */
    0xb9, 0x26, 0x00, 0x00, 0x00,             /* mov $0x26,%ecx */
    0x31, 0xc0,                               /* xor %eax,%eax */
    0xf3, 0x48, 0xab,                         /* rep stos %rax,%es:(%rdi) */
    0xe8, 0x00, 0x00, 0x00, 0x00,             /* call main */
    0x41, 0x8b, 0x4f, 0x10,                   /* mov 0x10(%r15),%ecx */
    0x41, 0x0b, 0x4f, 0x20,                   /* or 0x20(%r15),%ecx */
    0x0f, 0x85, 0xca, 0x00, 0x00, 0x00,       /* jne fa <broken> */
    0x49, 0x89, 0xc4,                         /* mov %rax,%r12 */
    0xe8, 0x04, 0x03, 0x00, 0x00,             /* call 33c <cleanup> */
    0x4c, 0x89, 0xe0,                         /* mov %r12,%rax */
    0x49, 0x89, 0xe0,                         /* mov %rsp,%r8 */
    0x48, 0x83, 0xec, 0x40,                   /* sub $0x40,%rsp */
    0x49, 0x8d, 0x70, 0xff,                   /* lea -0x1(%r8),%rsi */
    0xc6, 0x06, 0x0a,                         /* movb $0xa,(%rsi) */
    0xe8, 0xae, 0x00, 0x00, 0x00,             /* call fc <digits> */
    0x45, 0x31, 0xc9,                         /* xor %r9d,%r9d */
    0xeb, 0x6e,                               /* jmp c1 <out> */
    /* trap: edi = start | code << 21, esi = end | (module + 1) << 21 */
    0x41, 0x89, 0xfc,                   /* mov %edi,%r12d */
    0x41, 0x89, 0xf5,                   /* mov %esi,%r13d */
    0xe8, 0xde, 0x02, 0x00, 0x00,       /* call 33c <cleanup> */
    0x49, 0x89, 0xe0,                   /* mov %rsp,%r8 */
    0x48, 0x83, 0xec, 0x40,             /* sub $0x40,%rsp */
    0x49, 0x8d, 0x70, 0xff,             /* lea -0x1(%r8),%rsi */
    0xc6, 0x06, 0x0a,                   /* movb $0xa,(%rsi) */
    0x44, 0x89, 0xe8,                   /* mov %r13d,%eax */
    0xc1, 0xe8, 0x15,                   /* shr $0x15,%eax */
    0x74, 0x10,                         /* je 84 <trap+0x31> */
    0xff, 0xc8,                         /* dec %eax */
    0xe8, 0x81, 0x00, 0x00, 0x00,       /* call fc <digits> */
    0x48, 0x83, 0xee, 0x02,             /* sub $0x2,%rsi */
    0x66, 0xc7, 0x06, 0x20, 0x6d,       /* movw $0x6d20,(%rsi) */
    0x44, 0x89, 0xe8,                   /* mov %r13d,%eax */
    0x25, 0xff, 0xff, 0x1f, 0x00,       /* and $0x1fffff,%eax */
    0xe8, 0x6b, 0x00, 0x00, 0x00,       /* call fc <digits> */
    0x48, 0xff, 0xce,                   /* dec %rsi */
    0xc6, 0x06, 0x20,                   /* movb $0x20,(%rsi) */
    0x44, 0x89, 0xe0,                   /* mov %r12d,%eax */
    0x25, 0xff, 0xff, 0x1f, 0x00,       /* and $0x1fffff,%eax */
    0xe8, 0x58, 0x00, 0x00, 0x00,       /* call fc <digits> */
    0x48, 0xff, 0xce,                   /* dec %rsi */
    0xc6, 0x06, 0x20,                   /* movb $0x20,(%rsi) */
    0x44, 0x89, 0xe0,                   /* mov %r12d,%eax */
    0xc1, 0xe8, 0x15,                   /* shr $0x15,%eax */
    0xe8, 0x47, 0x00, 0x00, 0x00,       /* call fc <digits> */
    0x48, 0xff, 0xce,                   /* dec %rsi */
    0xc6, 0x06, 0x45,                   /* movb $0x45,(%rsi) */
    0x41, 0xb9, 0x01, 0x00, 0x00, 0x00, /* mov $0x1,%r9d */
    /* out: writes from rsi up to r8, then exits with r9d */
    0x4c, 0x89, 0xc2,                   /* mov %r8,%rdx */
    0x48, 0x29, 0xf2,                   /* sub %rsi,%rdx */
    0x74, 0x27,                         /* je f0 <out+0x2f> */
    0xbf, 0x01, 0x00, 0x00, 0x00,       /* mov $0x1,%edi */
    0xb8, 0x01, 0x00, 0x00, 0x00,       /* mov $0x1,%eax */
    0x0f, 0x05,                         /* syscall */
    0x48, 0x83, 0xf8, 0xfc,             /* cmp $0xfffffffffffffffc,%rax */
    0x74, 0xe6,                         /* je c1 <out> */
    0x48, 0x85, 0xc0,                   /* test %rax,%rax */
    0x7e, 0x05,                         /* jle e5 <out+0x24> */
    0x48, 0x01, 0xc6,                   /* add %rax,%rsi */
    0xeb, 0xdc,                         /* jmp c1 <out> */
    0x45, 0x85, 0xc9,                   /* test %r9d,%r9d */
    0x75, 0x06,                         /* jne f0 <out+0x2f> */
    0x41, 0xb9, 0x02, 0x00, 0x00, 0x00, /* mov $0x2,%r9d */
    0x44, 0x89, 0xcf,                   /* mov %r9d,%edi */
    0xb8, 0xe7, 0x00, 0x00, 0x00,       /* mov $0xe7,%eax */
    0x0f, 0x05,                         /* syscall */
    /* broken: the state contradicts itself, and nothing goes on from there */
    0x0f, 0x0b, /* ud2 */
    /* digits: rax in decimal, downwards from rsi */
    0xb9, 0x0a, 0x00, 0x00, 0x00, /* mov $0xa,%ecx */
    0x31, 0xd2,                   /* xor %edx,%edx */
    0x48, 0xf7, 0xf1,             /* div %rcx */
    0x80, 0xc2, 0x30,             /* add $0x30,%dl */
    0x48, 0xff, 0xce,             /* dec %rsi */
    0x88, 0x16,                   /* mov %dl,(%rsi) */
    0x48, 0x85, 0xc0,             /* test %rax,%rax */
    0x75, 0xee,                   /* jne 101 <digits+0x5> */
    0xc3,                         /* ret */
#include "backend/native/x64/buffers.h"
};
const Runtime64 x64_memory_runtime = {.bytes = runtime,
                                      .size = sizeof runtime,
                                      .main = 0x1e,
                                      .routine = {[ROUTINE_TRAP] = 0x53,
                                                  [ROUTINE_ENTER] = 0x13f,
                                                  [ROUTINE_LEAVE] = 0x158,
                                                  [ROUTINE_ALLOC] = 0x189,
                                                  [ROUTINE_NEW] = 0x1a8,
                                                  [ROUTINE_DROP] = 0x2b4}};
