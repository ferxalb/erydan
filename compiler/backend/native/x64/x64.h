#ifndef X64_H
#define X64_H
/* The instructions of one function between selection and encoding. Private to
   this directory and to arm64, which writes the same operations as the
   instructions of another machine. Every operand is final: a register, a word
   of the frame or a constant. rax, rcx and rdx are never lent out, so any
   operation can load through them, and no instruction needs a register that
   does not exist. */
#include "backend/native/native.h"
enum {
  RAX,
  RCX,
  RDX,
  RBX,
  RSP,
  RBP,
  RSI,
  RDI,
  R8,
  R9,
  R10,
  R11,
  R12,
  R13,
  R14,
  R15 /* arm64.h goes on from here */
};
typedef enum {
  M_MOV, /* to, from. A constant 0 also clears the flags */
  M_ADD,
  M_ADC, /* from: 0, so `to` and the carry of the instruction before it */
  M_OR,
  M_AND,
  M_SUB,
  M_XOR,
  M_CMP,
  M_TEST, /* to with itself */
  M_IMUL, /* to = to * from, or to = from * value */
  M_IMUL3,
  M_MUL,
  M_SHORTEST, /* rax by rcx without sign, in 32 bits if both have no more. Of
                 this and M_IDIV `bytes` says what is read: 1 the quotient, 2
                 the rest, 3 both, and of M_MUL that 1 is the upper half */
  M_IDIV,
  M_NEG,
  M_NOT,
  M_CQO,
  M_SHL, /* by rcx or by a constant */
  M_SHR,
  M_SAR,
  M_ROR,    /* of the low 32 bits by a constant. The upper ones become 0 */
  M_SET,    /* the low byte of `to`, by cc */
  M_EXTEND, /* to = the low `bytes` of from, with the sign if `sign` */
  M_JUMP,   /* to `label`, if cc says so or always */
  M_LEA,    /* to = the address of `from` */
  M_STORE,  /* the low `bytes` of from into memory */
  M_FILL,   /* rcx words at rdi become rax, upwards */
  M_COPY,   /* rcx words at rdi become those at rsi, upwards */
  M_PUT,    /* the bytes of bulk.c */
  M_FIND,
  M_COUNT,
  M_EQ,
  M_PREFIX,
  M_WORDS,
  M_PAIR,
  M_WIDE,   /* the code of the loop `label`: see wide.c */
  M_CALL,   /* the function `label`, or a routine of the runtime */
  M_RET,
  M_PUSH,
  M_POP,
  M_ENTER, /* only for arm64: the whole frame, with the registers it keeps */
  M_LEAVE, /* and the way back out of it */
  M_STOP,  /* int3 */
  M_LABEL
} MachineOp;
enum { ALWAYS = 16 };
enum { /* condition codes of the architecture */
       CC_O = 0,
       CC_B = 2,
       CC_AE = 3,
       CC_E = 4,
       CC_NE = 5,
       CC_BE = 6,
       CC_A = 7,
       CC_L = 12,
       CC_GE = 13,
       CC_LE = 14,
       CC_G = 15
};
/* AREA is no place but an address, that of the stack at `offset`. MEMORY is
   what an address in a register, or rsp, leads to. */
typedef enum { REGISTER, STACK, NUMBER, AREA, MEMORY } OperandKind;
typedef struct {
  OperandKind kind;
  union {
    uint32_t reg;
    uint32_t offset; /* bytes above rsp */
    uint64_t value;
    struct {
      unsigned char base, index, scale; /* scale 0: no index */
      int32_t distance;
    } memory;
  };
} Operand;
typedef struct {
  unsigned char op, cc, bytes;
  uint16_t length; /* the encoder's */
  bool sign;
  bool half; /* M_ADD, M_SUB and M_NOT: in 32 bits, and the upper ones become 0
              */
  uint32_t label; /* a block, `blocks` + a trap, or a target of a link */
  Operand to, from;
  uint64_t value;
} Machine;
/* An unbroken run of discriminants of an enum. */
typedef struct {
  uint64_t low, span;
} Stretch;
struct Selection {
  const IR *p;
  Work *w;
  Machine *code;
  uint32_t n, room;
  uint32_t block; /* the one that is being made, by its own number */
  struct TrapSite {
    uint32_t what[2];
  } *trap;
  uint32_t traps, trap_room;
  unsigned char *draft;  /* the encoder's: all but the jumps */
  uint32_t *label;       /* the encoder's: offsets of blocks and traps */
  Stretch run[VARIANTS]; /* of every enum, each from the lowest up */
  uint16_t first_run[TYPES], runs[TYPES];
  bool overflow;    /* more instructions than were reckoned with */
  bool framed;      /* a frame is entered and left by M_ENTER and M_LEAVE */
  uint32_t *length; /* arm64's: bytes of each, as one may be many */
};
/* bulk.c. Fixed byte sequences for PUT_BYTES and bulk read operations. */
enum {
  BULK_BYTES = 164,
  BULK_FIND_BYTES = 294,
  BULK_COUNT_BYTES = 240,
  BULK_EQ_BYTES = 316,
  BULK_PREFIX_BYTES = 322,
  BULK_WORDS_BYTES = 291,
  BULK_PAIR_BYTES = 177
};
extern const unsigned char x64_bulk[BULK_BYTES];
extern const unsigned char x64_find[BULK_FIND_BYTES];
extern const unsigned char x64_count[BULK_COUNT_BYTES];
extern const unsigned char x64_eq[BULK_EQ_BYTES];
extern const unsigned char x64_prefix[BULK_PREFIX_BYTES];
extern const unsigned char x64_words[BULK_WORDS_BYTES];
extern const unsigned char x64_pair[BULK_PAIR_BYTES];
/* encode.c. The bytes of M_SHORTEST. */
enum { SHORTEST_BYTES = 21 };
/* form.c, or form_part.c in its place, which is the same in Erydan. The bytes of
   `n` instructions, and the length of each. An instruction of M_JUMP, M_LABEL,
   M_ENTER or M_LEAVE has none. False if one could not fit in `room`. */
enum { FORM_BYTES = 15 }; /* bytes of one instruction */
bool x64_form(Machine *, uint32_t n, unsigned char *out, uint32_t room,
              uint32_t *size);
/* A runtime as bytes: where the call of main has its distance and where each
   routine is, 0 for one it lacks. */
typedef struct {
  const unsigned char *bytes;
  uint32_t size, main, routine[ROUTINES];
  /* Where the constants for an application go. 0 for a runtime of MODE_RESULT
     alone, as each lies past the first instruction. */
  uint32_t mode, status, stream;
} Runtime64;
extern const Runtime64 x64_memory_runtime; /* memory.c */
extern const Runtime64 x64_plain_host_runtime,
    x64_memory_host_runtime; /* host.c */
/* network.c. The routines for sockets and the clock, which are a part of a
   runtime and have their places in it. */
enum { NETWORK_PART = 1373 };
extern const Runtime64 x64_network_part;
/* access.c. The runtime for arguments, and for files and sockets as well, put
   together in `to`, which `r` then speaks of. */
enum { ACCESS_RUNTIME = 1603 + NETWORK_PART };
void x64_access_runtime(bool with_files, bool with_network, Runtime64 *r,
                        unsigned char to[ACCESS_RUNTIME]);
/* store.c. The snapshot store (ADR 038), behind the runtime of access.c when
   needs.store is true: with store_part on macOS and with the bytes of
   store_linux.c, which are fewer, on Linux. */
enum {
  STORE_PART = 0x6e3,
  STORE_LINUX = 0x654,
  STORE_RUNTIME = ACCESS_RUNTIME + 5 + STORE_PART
};
extern const unsigned char x64_store_linux[STORE_LINUX];
void x64_store_runtime(bool with_files, bool with_network, System system,
                       Runtime64 *r, unsigned char to[STORE_RUNTIME]);
/* What stands on macOS between a runtime and the functions of the system. */
typedef struct {
  const unsigned char *bytes;
  uint32_t size;
} Part64;
/* queue.c. Those that are others in a program with sockets. */
typedef enum {
  QUEUE_SHUT,
  QUEUE_SPARE,
  QUEUE_SOCKET,
  QUEUE_ACCEPT,
  QUEUE_WAIT,
  QUEUE_PARTS
} QueuePart;
extern const Part64 x64_queue_part[QUEUE_PARTS];
/* darwin.c. What macOS has before a runtime, and what it does to the one that
   begins at `from` and ends with the text. */
bool x64_darwin_entry(Code *, bool with_network, bool with_store);
bool x64_darwin(Code *, uint32_t from);
#endif
