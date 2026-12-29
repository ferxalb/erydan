#ifndef NAMES_H
#define NAMES_H
/* What the modules of one program declare, and the identity of each name. A
   name has one identity in the whole program, so that a field or variant of
   one module can be asked for in another. A module sees its own items, each
   from where it is declared, and the public items of the modules it imports. */
#include "ir/internal.h"
/* Identities are 16 bits in EryIR. */
enum { NAMES = UINT16_MAX };
typedef struct {
  const unsigned char *text;
  unsigned length;
} Name;
typedef struct {
  Name *name;
  uint32_t *index; /* open addressing: identity plus one, 0 empty */
  unsigned count, cap, slots;
  Name init_name[32];
  uint32_t init_index[64];
} Names;
/* Identity of a spelling, which must outlive the table. False without memory or
   past NAMES, told apart by *full. */
bool intern(Names *, const unsigned char *, unsigned length, unsigned *id,
            bool *full);
void forget_names(Names *);

enum { ITEM_FUNCTION = 1, ITEM_GENERIC, ITEM_TYPE, ITEM_IMPORT };
typedef struct {
  Span at;        /* the name, in the source of the module */
  uint32_t index; /* function, generic, type id or module */
  uint16_t name;  /* identity */
  unsigned char kind;
  bool shared;
  uint32_t ordinal; /* of a function, among those its module declares */
} Item;
typedef struct {
  uint32_t head, tail; /* 1-based first item index, 0-based last item index */
} ScopeSlot;
typedef struct {
  unsigned source; /* its place among the sources */
  Item *item;
  uint32_t *next;    /* next item index > k with same item[k].name, UINT32_MAX none */
  ScopeSlot *bucket; /* open-addressed by name */
  unsigned count, cap, distinct, slots;
  Item init_item[16];
  uint32_t init_next[16];
  ScopeSlot init_bucket[32];
} Scope;
bool scope_add(Scope *, Item);
void scope_rebuild(Scope *);
void forget_scope(Scope *);
/* The item of one of these kinds (a bit per kind) with this name among the
   first `visible`, or NULL. */
const Item *find_item(const Scope *, unsigned visible, unsigned name,
                      unsigned kinds);
#endif
