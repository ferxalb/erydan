/* The runtimes of a native program that uses the standard streams or is an
   application: the ones of runtime.c and memory.c, with the same routines, and
   three more that move bytes. Written once, as bytes, like those.

   Three constants in them say how the process ends. As MODE_RESULT it ends as
   any other program does. As MODE_APPLICATION it writes nothing for a result:
   the status is the result, or 120 if that is more than 119. A trap goes to the
   standard error, with status 121. The witness knows each mode by its own
   digest, so no other constant can stand there.

   The entry asks the system to ignore the signal of a pipe that nobody reads,
   so that a write to one gives an answer.

   What a caller may rely on, for read, write and error with an address in rdi
   and a length in rsi, both of a slice of u8:
     - An empty slice makes no system call, and rax is 0.
     - Otherwise there is one transfer of at most rsi bytes between that slice
       and descriptor 0, 1 or 2. It is made again if a signal interrupted it.
       rax is how many bytes moved, 0 only for the end of the input, or
       HOST_CLOSED if nobody reads the stream, or HOST_FAILED for all else.
     - No other memory changes, and only the registers that any call may change.

   No witness reads these bytes. They are part of what is trusted, and the suite
   `runtime` follows them against what is said here. */
#include "backend/native/x64/x64.h"
static const unsigned char alone[] = {
    /* entry: the stack pointer is at the argument count */
    0x31, 0xed,                         /* xor %ebp,%ebp */
    0x48, 0x83, 0xe4, 0xf0,             /* and $0xfffffffffffffff0,%rsp */
    0x6a, 0x00,                         /* push $0x0 */
    0x6a, 0x00,                         /* push $0x0 */
    0x6a, 0x00,                         /* push $0x0 */
    0x6a, 0x01,                         /* push $0x1 */
    0xbf, 0x0d, 0x00, 0x00, 0x00,       /* mov $0xd,%edi */
    0x48, 0x89, 0xe6,                   /* mov %rsp,%rsi */
    0x31, 0xd2,                         /* xor %edx,%edx */
    0x41, 0xba, 0x08, 0x00, 0x00, 0x00, /* mov $0x8,%r10d */
    0xb8, 0x0d, 0x00, 0x00, 0x00,       /* mov $0xd,%eax */
    0x0f, 0x05,                         /* syscall */
    0x48, 0x83, 0xc4, 0x20,             /* add $0x20,%rsp */
    /* main */
    0xe8, 0x00, 0x00, 0x00, 0x00, /* call 2e */
    /* the end of an application, if the constant says that this is one */
    0xb9, 0x00, 0x00, 0x00, 0x00,       /* mov $0x0,%ecx */
    0x85, 0xc9,                         /* test %ecx,%ecx */
    0x74, 0x13,                         /* je 4a */
    0x41, 0xb9, 0x78, 0x00, 0x00, 0x00, /* mov $0x78,%r9d */
    0x48, 0x83, 0xf8, 0x77,             /* cmp $0x77,%rax */
    0x44, 0x0f, 0x46, 0xc8,             /* cmovbe %eax,%r9d */
    0xe9, 0xb0, 0x00, 0x00, 0x00,       /* jmp fa */
    /* any other end: the result as text */
    0x49, 0x89, 0xe0,             /* mov %rsp,%r8 */
    0x48, 0x83, 0xec, 0x40,       /* sub $0x40,%rsp */
    0x49, 0x8d, 0x70, 0xff,       /* lea -0x1(%r8),%rsi */
    0xc6, 0x06, 0x0a,             /* movb $0xa,(%rsi) */
    0xe8, 0xa9, 0x00, 0x00, 0x00, /* call 106 */
    0x45, 0x31, 0xc9,             /* xor %r9d,%r9d */
    0xeb, 0x69,                   /* jmp cb */
    /* trap: edi = start | code << 21, esi = end | (module + 1) << 21 */
    0x49, 0x89, 0xe0,             /* mov %rsp,%r8 */
    0x48, 0x83, 0xec, 0x40,       /* sub $0x40,%rsp */
    0x41, 0x89, 0xfa,             /* mov %edi,%r10d */
    0x41, 0x89, 0xf1,             /* mov %esi,%r9d */
    0x49, 0x8d, 0x70, 0xff,       /* lea -0x1(%r8),%rsi */
    0xc6, 0x06, 0x0a,             /* movb $0xa,(%rsi) */
    0x44, 0x89, 0xc8,             /* mov %r9d,%eax */
    0xc1, 0xe8, 0x15,             /* shr $0x15,%eax */
    0x74, 0x10,                   /* je 8e */
    0xff, 0xc8,                   /* dec %eax */
    0xe8, 0x81, 0x00, 0x00, 0x00, /* call 106 */
    0x48, 0x83, 0xee, 0x02,       /* sub $0x2,%rsi */
    0x66, 0xc7, 0x06, 0x20, 0x6d, /* movw $0x6d20,(%rsi) */
    0x44, 0x89, 0xc8,             /* mov %r9d,%eax */
    0x25, 0xff, 0xff, 0x1f, 0x00, /* and $0x1fffff,%eax */
    0xe8, 0x6b, 0x00, 0x00, 0x00, /* call 106 */
    0x48, 0xff, 0xce,             /* dec %rsi */
    0xc6, 0x06, 0x20,             /* movb $0x20,(%rsi) */
    0x44, 0x89, 0xd0,             /* mov %r10d,%eax */
    0x25, 0xff, 0xff, 0x1f, 0x00, /* and $0x1fffff,%eax */
    0xe8, 0x58, 0x00, 0x00, 0x00, /* call 106 */
    0x48, 0xff, 0xce,             /* dec %rsi */
    0xc6, 0x06, 0x20,             /* movb $0x20,(%rsi) */
    0x44, 0x89, 0xd0,             /* mov %r10d,%eax */
    0xc1, 0xe8, 0x15,             /* shr $0x15,%eax */
    0xe8, 0x47, 0x00, 0x00, 0x00, /* call 106 */
    0x48, 0xff, 0xce,             /* dec %rsi */
    0xc6, 0x06, 0x45,             /* movb $0x45,(%rsi) */
    /* the status of a trap */
    0x41, 0xb9, 0x01, 0x00, 0x00, 0x00, /* mov $0x1,%r9d */
    0x4c, 0x89, 0xc2,                   /* mov %r8,%rdx */
    0x48, 0x29, 0xf2,                   /* sub %rsi,%rdx */
    0x74, 0x27,                         /* je fa */
    /* the stream that text goes to */
    0xbf, 0x01, 0x00, 0x00, 0x00,       /* mov $0x1,%edi */
    0xb8, 0x01, 0x00, 0x00, 0x00,       /* mov $0x1,%eax */
    0x0f, 0x05,                         /* syscall */
    0x48, 0x83, 0xf8, 0xfc,             /* cmp $0xfffffffffffffffc,%rax */
    0x74, 0xe6,                         /* je cb */
    0x48, 0x85, 0xc0,                   /* test %rax,%rax */
    0x7e, 0x05,                         /* jle ef */
    0x48, 0x01, 0xc6,                   /* add %rax,%rsi */
    0xeb, 0xdc,                         /* jmp cb */
    0x45, 0x85, 0xc9,                   /* test %r9d,%r9d */
    0x75, 0x06,                         /* jne fa */
    0x41, 0xb9, 0x02, 0x00, 0x00, 0x00, /* mov $0x2,%r9d */
    0x44, 0x89, 0xcf,                   /* mov %r9d,%edi */
    0xb8, 0xe7, 0x00, 0x00, 0x00,       /* mov $0xe7,%eax */
    0x0f, 0x05,                         /* syscall */
    0x0f, 0x0b,                         /* ud2 */
    0xb9, 0x0a, 0x00, 0x00, 0x00,       /* mov $0xa,%ecx */
    0x31, 0xd2,                         /* xor %edx,%edx */
    0x48, 0xf7, 0xf1,                   /* div %rcx */
    0x80, 0xc2, 0x30,                   /* add $0x30,%dl */
    0x48, 0xff, 0xce,                   /* dec %rsi */
    0x88, 0x16,                         /* mov %dl,(%rsi) */
    0x48, 0x85, 0xc0,                   /* test %rax,%rax */
    0x75, 0xee,                         /* jne 10b */
    0xc3,                               /* ret */
    /* read: at most rsi bytes to rdi, and rax says how many */
    0x31, 0xc0,                               /* xor %eax,%eax */
    0x48, 0x85, 0xf6,                         /* test %rsi,%rsi */
    0x74, 0x1e,                               /* je 143 */
    0x48, 0x89, 0xf2,                         /* mov %rsi,%rdx */
    0x48, 0x89, 0xfe,                         /* mov %rdi,%rsi */
    0x31, 0xff,                               /* xor %edi,%edi */
    0x31, 0xc0,                               /* xor %eax,%eax */
    0x0f, 0x05,                               /* syscall */
    0x48, 0x83, 0xf8, 0xfc,                   /* cmp $0xfffffffffffffffc,%rax */
    0x74, 0xf6,                               /* je 12d */
    0x48, 0x85, 0xc0,                         /* test %rax,%rax */
    0x79, 0x07,                               /* jns 143 */
    0x48, 0xc7, 0xc0, 0xfe, 0xff, 0xff, 0xff, /* mov $0xfffffffffffffffe,%rax */
    0xc3,                                     /* ret */
    /* write: the same from rdi to the standard output */
    0x41, 0xb8, 0x01, 0x00, 0x00, 0x00, /* mov $0x1,%r8d */
    0xeb, 0x06,                         /* jmp 152 */
    /* and to the standard error */
    0x41, 0xb8, 0x02, 0x00, 0x00, 0x00,       /* mov $0x2,%r8d */
    0x31, 0xc0,                               /* xor %eax,%eax */
    0x48, 0x85, 0xf6,                         /* test %rsi,%rsi */
    0x74, 0x2b,                               /* je 184 */
    0x48, 0x89, 0xf2,                         /* mov %rsi,%rdx */
    0x48, 0x89, 0xfe,                         /* mov %rdi,%rsi */
    0x44, 0x89, 0xc7,                         /* mov %r8d,%edi */
    0xb8, 0x01, 0x00, 0x00, 0x00,             /* mov $0x1,%eax */
    0x0f, 0x05,                               /* syscall */
    0x48, 0x83, 0xf8, 0xfc,                   /* cmp $0xfffffffffffffffc,%rax */
    0x74, 0xf3,                               /* je 162 */
    0x48, 0x85, 0xc0,                         /* test %rax,%rax */
    0x7f, 0x10,                               /* jg 184 */
    0x48, 0x83, 0xf8, 0xe0,                   /* cmp $0xffffffffffffffe0,%rax */
    0x48, 0xc7, 0xc0, 0xfe, 0xff, 0xff, 0xff, /* mov $0xfffffffffffffffe,%rax */
    0x75, 0x03,                               /* jne 184 */
    0x48, 0xff, 0xc0,                         /* inc %rax */
    0xc3,                                     /* ret */
};
static const unsigned char memory[] = {
    /* entry: the stack pointer is at the argument count */
    0x31, 0xed,                               /* xor %ebp,%ebp */
    0x48, 0x83, 0xe4, 0xf0,                   /* and $0xfffffffffffffff0,%rsp */
    0x48, 0x81, 0xec, 0x30, 0x01, 0x00, 0x00, /* sub $0x130,%rsp */
    0x49, 0x89, 0xe7,                         /* mov %rsp,%r15 */
    0x48, 0x89, 0xe7,                         /* mov %rsp,%rdi */
    0xb9, 0x26, 0x00, 0x00, 0x00,             /* mov $0x26,%ecx */
    0x31, 0xc0,                               /* xor %eax,%eax */
    0xf3, 0x48, 0xab,                         /* rep stos %rax,%es:(%rdi) */
    0x6a, 0x00,                               /* push $0x0 */
    0x6a, 0x00,                               /* push $0x0 */
    0x6a, 0x00,                               /* push $0x0 */
    0x6a, 0x01,                               /* push $0x1 */
    0xbf, 0x0d, 0x00, 0x00, 0x00,             /* mov $0xd,%edi */
    0x48, 0x89, 0xe6,                         /* mov %rsp,%rsi */
    0x31, 0xd2,                               /* xor %edx,%edx */
    0x41, 0xba, 0x08, 0x00, 0x00, 0x00,       /* mov $0x8,%r10d */
    0xb8, 0x0d, 0x00, 0x00, 0x00,             /* mov $0xd,%eax */
    0x0f, 0x05,                               /* syscall */
    0x48, 0x83, 0xc4, 0x20,                   /* add $0x20,%rsp */
    /* main */
    0xe8, 0x00, 0x00, 0x00, 0x00,       /* call 45 */
    0x41, 0x8b, 0x4f, 0x10,             /* mov 0x10(%r15),%ecx */
    0x41, 0x0b, 0x4f, 0x20,             /* or 0x20(%r15),%ecx */
    0x0f, 0x85, 0xe6, 0x00, 0x00, 0x00, /* jne 139 */
    0x49, 0x89, 0xc4,                   /* mov %rax,%r12 */
    0xe8, 0x20, 0x03, 0x00, 0x00,       /* call 37b */
    0x4c, 0x89, 0xe0,                   /* mov %r12,%rax */
    /* the end of an application, if the constant says that this is one */
    0xb9, 0x00, 0x00, 0x00, 0x00,       /* mov $0x0,%ecx */
    0x85, 0xc9,                         /* test %ecx,%ecx */
    0x74, 0x13,                         /* je 7a */
    0x41, 0xb9, 0x78, 0x00, 0x00, 0x00, /* mov $0x78,%r9d */
    0x48, 0x83, 0xf8, 0x77,             /* cmp $0x77,%rax */
    0x44, 0x0f, 0x46, 0xc8,             /* cmovbe %eax,%r9d */
    0xe9, 0xb5, 0x00, 0x00, 0x00,       /* jmp 12f */
    /* any other end: the result as text */
    0x49, 0x89, 0xe0,             /* mov %rsp,%r8 */
    0x48, 0x83, 0xec, 0x40,       /* sub $0x40,%rsp */
    0x49, 0x8d, 0x70, 0xff,       /* lea -0x1(%r8),%rsi */
    0xc6, 0x06, 0x0a,             /* movb $0xa,(%rsi) */
    0xe8, 0xae, 0x00, 0x00, 0x00, /* call 13b */
    0x45, 0x31, 0xc9,             /* xor %r9d,%r9d */
    0xeb, 0x6e,                   /* jmp 100 */
    /* trap: edi = start | code << 21, esi = end | (module + 1) << 21 */
    0x41, 0x89, 0xfc,             /* mov %edi,%r12d */
    0x41, 0x89, 0xf5,             /* mov %esi,%r13d */
    0xe8, 0xde, 0x02, 0x00, 0x00, /* call 37b */
    0x49, 0x89, 0xe0,             /* mov %rsp,%r8 */
    0x48, 0x83, 0xec, 0x40,       /* sub $0x40,%rsp */
    0x49, 0x8d, 0x70, 0xff,       /* lea -0x1(%r8),%rsi */
    0xc6, 0x06, 0x0a,             /* movb $0xa,(%rsi) */
    0x44, 0x89, 0xe8,             /* mov %r13d,%eax */
    0xc1, 0xe8, 0x15,             /* shr $0x15,%eax */
    0x74, 0x10,                   /* je c3 */
    0xff, 0xc8,                   /* dec %eax */
    0xe8, 0x81, 0x00, 0x00, 0x00, /* call 13b */
    0x48, 0x83, 0xee, 0x02,       /* sub $0x2,%rsi */
    0x66, 0xc7, 0x06, 0x20, 0x6d, /* movw $0x6d20,(%rsi) */
    0x44, 0x89, 0xe8,             /* mov %r13d,%eax */
    0x25, 0xff, 0xff, 0x1f, 0x00, /* and $0x1fffff,%eax */
    0xe8, 0x6b, 0x00, 0x00, 0x00, /* call 13b */
    0x48, 0xff, 0xce,             /* dec %rsi */
    0xc6, 0x06, 0x20,             /* movb $0x20,(%rsi) */
    0x44, 0x89, 0xe0,             /* mov %r12d,%eax */
    0x25, 0xff, 0xff, 0x1f, 0x00, /* and $0x1fffff,%eax */
    0xe8, 0x58, 0x00, 0x00, 0x00, /* call 13b */
    0x48, 0xff, 0xce,             /* dec %rsi */
    0xc6, 0x06, 0x20,             /* movb $0x20,(%rsi) */
    0x44, 0x89, 0xe0,             /* mov %r12d,%eax */
    0xc1, 0xe8, 0x15,             /* shr $0x15,%eax */
    0xe8, 0x47, 0x00, 0x00, 0x00, /* call 13b */
    0x48, 0xff, 0xce,             /* dec %rsi */
    0xc6, 0x06, 0x45,             /* movb $0x45,(%rsi) */
    /* the status of a trap */
    0x41, 0xb9, 0x01, 0x00, 0x00, 0x00, /* mov $0x1,%r9d */
    0x4c, 0x89, 0xc2,                   /* mov %r8,%rdx */
    0x48, 0x29, 0xf2,                   /* sub %rsi,%rdx */
    0x74, 0x27,                         /* je 12f */
    /* the stream that text goes to */
    0xbf, 0x01, 0x00, 0x00, 0x00,       /* mov $0x1,%edi */
    0xb8, 0x01, 0x00, 0x00, 0x00,       /* mov $0x1,%eax */
    0x0f, 0x05,                         /* syscall */
    0x48, 0x83, 0xf8, 0xfc,             /* cmp $0xfffffffffffffffc,%rax */
    0x74, 0xe6,                         /* je 100 */
    0x48, 0x85, 0xc0,                   /* test %rax,%rax */
    0x7e, 0x05,                         /* jle 124 */
    0x48, 0x01, 0xc6,                   /* add %rax,%rsi */
    0xeb, 0xdc,                         /* jmp 100 */
    0x45, 0x85, 0xc9,                   /* test %r9d,%r9d */
    0x75, 0x06,                         /* jne 12f */
    0x41, 0xb9, 0x02, 0x00, 0x00, 0x00, /* mov $0x2,%r9d */
    0x44, 0x89, 0xcf,                   /* mov %r9d,%edi */
    0xb8, 0xe7, 0x00, 0x00, 0x00,       /* mov $0xe7,%eax */
    0x0f, 0x05,                         /* syscall */
    0x0f, 0x0b,                         /* ud2 */
    0xb9, 0x0a, 0x00, 0x00, 0x00,       /* mov $0xa,%ecx */
    0x31, 0xd2,                         /* xor %edx,%edx */
    0x48, 0xf7, 0xf1,                   /* div %rcx */
    0x80, 0xc2, 0x30,                   /* add $0x30,%dl */
    0x48, 0xff, 0xce,                   /* dec %rsi */
    0x88, 0x16,                         /* mov %dl,(%rsi) */
    0x48, 0x85, 0xc0,                   /* test %rax,%rax */
    0x75, 0xee,                         /* jne 140 */
    0xc3,                               /* ret */
#include "backend/native/x64/buffers.h"
    /* read: at most rsi bytes to rdi, and rax says how many */
    0x31, 0xc0,                               /* xor %eax,%eax */
    0x48, 0x85, 0xf6,                         /* test %rsi,%rsi */
    0x74, 0x1e,                               /* je 3f8 */
    0x48, 0x89, 0xf2,                         /* mov %rsi,%rdx */
    0x48, 0x89, 0xfe,                         /* mov %rdi,%rsi */
    0x31, 0xff,                               /* xor %edi,%edi */
    0x31, 0xc0,                               /* xor %eax,%eax */
    0x0f, 0x05,                               /* syscall */
    0x48, 0x83, 0xf8, 0xfc,                   /* cmp $0xfffffffffffffffc,%rax */
    0x74, 0xf6,                               /* je 3e2 */
    0x48, 0x85, 0xc0,                         /* test %rax,%rax */
    0x79, 0x07,                               /* jns 3f8 */
    0x48, 0xc7, 0xc0, 0xfe, 0xff, 0xff, 0xff, /* mov $0xfffffffffffffffe,%rax */
    0xc3,                                     /* ret */
    /* write: the same from rdi to the standard output */
    0x41, 0xb8, 0x01, 0x00, 0x00, 0x00, /* mov $0x1,%r8d */
    0xeb, 0x06,                         /* jmp 407 */
    /* and to the standard error */
    0x41, 0xb8, 0x02, 0x00, 0x00, 0x00,       /* mov $0x2,%r8d */
    0x31, 0xc0,                               /* xor %eax,%eax */
    0x48, 0x85, 0xf6,                         /* test %rsi,%rsi */
    0x74, 0x2b,                               /* je 439 */
    0x48, 0x89, 0xf2,                         /* mov %rsi,%rdx */
    0x48, 0x89, 0xfe,                         /* mov %rdi,%rsi */
    0x44, 0x89, 0xc7,                         /* mov %r8d,%edi */
    0xb8, 0x01, 0x00, 0x00, 0x00,             /* mov $0x1,%eax */
    0x0f, 0x05,                               /* syscall */
    0x48, 0x83, 0xf8, 0xfc,                   /* cmp $0xfffffffffffffffc,%rax */
    0x74, 0xf3,                               /* je 417 */
    0x48, 0x85, 0xc0,                         /* test %rax,%rax */
    0x7f, 0x10,                               /* jg 439 */
    0x48, 0x83, 0xf8, 0xe0,                   /* cmp $0xffffffffffffffe0,%rax */
    0x48, 0xc7, 0xc0, 0xfe, 0xff, 0xff, 0xff, /* mov $0xfffffffffffffffe,%rax */
    0x75, 0x03,                               /* jne 439 */
    0x48, 0xff, 0xc0,                         /* inc %rax */
    0xc3,                                     /* ret */
};
const Runtime64 x64_plain_host_runtime = {.bytes = alone,
                                          .size = sizeof alone,
                                          .main = 0x2a,
                                          .routine = {[ROUTINE_TRAP] = 0x62,
                                                      [ROUTINE_READ] = 0x11e,
                                                      [ROUTINE_WRITE] = 0x144,
                                                      [ROUTINE_ERROR] = 0x14c},
                                          .mode = 0x2f,
                                          .status = 0xc7,
                                          .stream = 0xd4};
const Runtime64 x64_memory_host_runtime = {.bytes = memory,
                                           .size = sizeof memory,
                                           .main = 0x41,
                                           .routine = {[ROUTINE_TRAP] = 0x92,
                                                       [ROUTINE_ENTER] = 0x17e,
                                                       [ROUTINE_LEAVE] = 0x197,
                                                       [ROUTINE_ALLOC] = 0x1c8,
                                                       [ROUTINE_NEW] = 0x1e7,
                                                       [ROUTINE_DROP] = 0x2f3,
                                                       [ROUTINE_READ] = 0x3d3,
                                                       [ROUTINE_WRITE] = 0x3f9,
                                                       [ROUTINE_ERROR] = 0x401},
                                           .mode = 0x5f,
                                           .status = 0xfc,
                                           .stream = 0x109};
