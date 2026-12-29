#ifndef INFER_H
#define INFER_H
#include "ir/internal.h"
/* A term is what the frontend knows about a type: a type from ir/internal.h, or
   OPEN plus a variable. Terms never reach EryIR.

   Each unannotated parameter has one variable for its type and one for the
   element type it has if it turns out to be storage. Each unannotated result
   has one, and a second for its elements if it is an owned buffer whose element
   type is open. Variables are numbered by function and position, so a signature
   needs no storage of its own. A variable stands for a set of candidate types
   that constraints only narrow. VIEW stands for element storage passed by loan.
   Whether the loan is shared or exclusive is an access mode, decided by use and
   not by unification. Ownership is decided by both. Once a function has been
   read, the candidates of each of its variables are all owners or none, so its
   callers know which without knowing the type. */
enum {
  OPEN = 256, /* above every type */
  RESULT = ARGS,
  ELEMENT, /* plus a parameter's position */
  RESULT_ELEMENT = ELEMENT + ARGS,
  POSITIONS,
  NUMERAL = 0x20000000u /* contextual numeral variable base */
};
_Static_assert((uint64_t)OPEN + (uint64_t)PROGRAM_FUNCS * POSITIONS < NUMERAL &&
                   (uint64_t)(BYTES / 2 + 1) < NUMERAL,
               "terms fit below NUMERAL");
/* Sets of types, 1 << type for each primitive and for VIEW. Declared types are
   not listed one by one: a set holds all structs or none, and all enums of one
   backing type or none. The bits of types that are never candidates serve. */
enum {
  WINDOW = 1 << VIEW,
  SIGNED = 1 << I8 | 1 << I16 | 1 << I32 | 1 << I64,
  INTEGER = 1 << U64 | 1 << U8 | 1 << U16 | 1 << U32 | SIGNED,
  PRIMITIVE = INTEGER | 1 << BOOL,
  RECORD = 1 << OWN,
  ENUM_U64 = 1,
  ENUM_U8 = 1 << 12,
  ENUM_U16 = 1 << 13,
  ENUM_U32 = 1 << 14,
  ENUMS = ENUM_U64 | ENUM_U8 | ENUM_U16 | ENUM_U32,
  VALUES = PRIMITIVE | RECORD | ENUMS,
  ANY = VALUES | WINDOW,
  OWNING = 1 << 15,   /* structs that own buffers */
  BUFFERED = 1 << 16, /* an owned buffer */
  OWNED = OWNING | BUFFERED
};
typedef struct {
  const IR *ir; /* for the declared types */
  const Layout *layout;
  bool used;
  bool minus_is_i64; /* a negative number that nothing decides, as Int */
  /* A representative holds its candidates above CANDIDATES. Any other cell is a
     term: the type it was decided to be, or a variable nearer to its
     representative. Variable cells grow with declared functions; numeral
     variables are indexed above NUMERAL in num_cell. */
  uint32_t *cell;
  unsigned ccell, nvar_cells;
  uint32_t *num_cell;
  /* Only for a contextual reading, which gives each number without a suffix a
     variable of its own: the instruction that makes it, twice, plus one if a
     minus belongs to it. */
  uint32_t *numeral;
  unsigned numerals, cnum, room;
  uint32_t init_cell[32 * POSITIONS];
  uint32_t init_num_cell[64];
  uint32_t init_numeral[64];
} Types;
bool reserve_types(Types *, unsigned functions);
void forget_types(Types *);
/* Opens a variable for a position: a parameter, RESULT, ELEMENT + parameter or
   RESULT_ELEMENT. */
uint32_t variable(Types *, unsigned function, unsigned position,
                  unsigned candidates);
uint32_t term_of(unsigned function, unsigned position);
/* Opens a variable for a number that instruction `at` makes. It may become any
   integer type, or any signed one after a minus. If nothing decides it, it is a
   u64: a preference, which no constraint has to respect. False without room or on OOM. */
bool numeral_variable(Types *, unsigned at, bool negative, uint32_t *term,
                      bool *oom);
/* The instructions behind `from` are one place further up now. */
void numerals_moved(Types *, unsigned from);
/* The type if it is decided, or would be by that preference, which then holds
   from here on. Otherwise 0. */
unsigned char preferred(Types *, uint32_t term);
/* Writes the types of all such numbers into the IR once the source has been
   read. False, with the number, if its type stays open (224) or cannot hold it
   (203). */
/* The 2026 edition: a parameter or result that only has to be an integer is a
   u64, as a number is that nothing decides. */
void prefer_integers(Types *);
bool settle_numerals(Types *, IR *, unsigned *code, Span *);
/* The set a type belongs to. */
unsigned set_of(const Types *, unsigned type);
/* The enums a value of this integer type converts to and from. */
unsigned backed_by(unsigned type);
/* The type if it is decided, otherwise a representative variable. */
uint32_t settle(Types *, uint32_t term);
/* The type if it is decided, otherwise 0. */
unsigned char decided(Types *, uint32_t term);
bool possible(Types *, uint32_t term, unsigned candidates);
/* Whether every candidate is an owner. */
bool owns(Types *, uint32_t term);
/* Each adds one constraint and is false if no candidate would remain. */
bool constrain(Types *, uint32_t term, unsigned candidates);
bool unify(Types *, uint32_t, uint32_t);
/* Writes the decided types of one function's signature into the IR. False, with
   the declaration, at the first position with more than one candidate. The
   variables of a function are numbered by its ordinal in its module. */
bool decide_signature(Types *, IR *, unsigned function, unsigned ordinal,
                      Span *);
/* Writes every type the frontend left as 0 into the functions of one module,
   given by ordinal, in one pass. */
bool elaborate(Types *, IR *, const uint32_t *functions, unsigned n, Span *);
#endif
