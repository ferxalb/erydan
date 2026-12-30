/* Name identities and the items of a module. */
#include "semantic/names.h"
#include <stdlib.h>
#include <string.h>
/* FNV-1a. A source can collide names on purpose, which costs at most a scan of
   the names the limits allow. */
static uint32_t hash(const unsigned char *s, unsigned n) {
  uint32_t h = UINT32_C(2166136261);
  for (unsigned i = 0; i < n; i++)
    h = (h ^ s[i]) * UINT32_C(16777619);
  return h;
}
static bool rehash(Names *t) {
  if (!t->index) {
    t->index = t->init_index;
    t->slots = sizeof t->init_index / sizeof *t->init_index;
    return true;
  }
  unsigned slots = (t->slots <= 64 ? 4 : 2) * t->slots;
  uint32_t *index = calloc(slots, sizeof *index);
  if (!index)
    return false;
  for (unsigned k = 0; k < t->count; k++) {
    unsigned at = hash(t->name[k].text, t->name[k].length) & (slots - 1);
    while (index[at])
      at = (at + 1) & (slots - 1);
    index[at] = k + 1;
  }
  if (t->index != t->init_index)
    free(t->index);
  t->index = index;
  t->slots = slots;
  return true;
}
bool intern(Names *t, const unsigned char *text, unsigned length, unsigned *id,
            bool *full) {
  *full = false;
  if ((!t->index || 2 * (t->count + 1) > t->slots) && !rehash(t))
    return false;
  unsigned at = hash(text, length) & (t->slots - 1);
  for (; t->index[at]; at = (at + 1) & (t->slots - 1)) {
    const Name *n = &t->name[t->index[at] - 1];
    if (n->length == length && !memcmp(n->text, text, length)) {
      *id = t->index[at] - 1;
      return true;
    }
  }
  if (t->count == NAMES) {
    *full = true;
    return false;
  }
  if (!t->name) {
    t->name = t->init_name;
    t->cap = sizeof t->init_name / sizeof *t->init_name;
  }
  if (t->count + 1 > t->cap) {
    unsigned next = (t->cap <= 32 ? 4 : 2) * t->cap;
    Name *grown = malloc(next * sizeof *grown);
    if (!grown)
      return false;
    memcpy(grown, t->name, t->cap * sizeof *grown);
    if (t->name != t->init_name)
      free(t->name);
    t->name = grown;
    t->cap = next;
  }
  t->name[t->count] = (Name){text, length};
  *id = t->count++;
  t->index[at] = t->count;
  return true;
}
void forget_names(Names *t) {
  if (t->name != t->init_name)
    free(t->name);
  if (t->index != t->init_index)
    free(t->index);
  t->name = NULL;
  t->index = NULL;
}
static uint32_t name_hash(unsigned name) {
  return (uint32_t)name * UINT32_C(2654435761);
}
static bool scope_rehash(Scope *s) {
  if (!s->bucket) {
    s->bucket = s->init_bucket;
    s->slots = sizeof s->init_bucket / sizeof *s->init_bucket;
    return true;
  }
  unsigned slots = (s->slots <= 32 ? 4 : 2) * s->slots;
  ScopeSlot *bucket = calloc(slots, sizeof *bucket);
  if (!bucket)
    return false;
  for (unsigned k = 0; k < s->count; k++)
    s->next[k] = UINT32_MAX;
  unsigned distinct = 0;
  for (unsigned k = 0; k < s->count; k++) {
    unsigned name = s->item[k].name;
    unsigned at = name_hash(name) & (slots - 1);
    while (bucket[at].head && s->item[bucket[at].head - 1].name != name)
      at = (at + 1) & (slots - 1);
    if (!bucket[at].head) {
      bucket[at] = (ScopeSlot){k + 1, k};
      distinct++;
    } else {
      s->next[bucket[at].tail] = k;
      bucket[at].tail = k;
    }
  }
  if (s->bucket != s->init_bucket)
    free(s->bucket);
  s->bucket = bucket;
  s->slots = slots;
  s->distinct = distinct;
  return true;
}
bool scope_add(Scope *s, Item item) {
  if (!s->item) {
    s->item = s->init_item;
    s->next = s->init_next;
    s->cap = sizeof s->init_item / sizeof *s->init_item;
  }
  if (s->count + 1 > s->cap) {
    unsigned next = (s->cap <= 16 ? 4 : 2) * s->cap;
    if (next > UINT32_MAX / sizeof *s->item || next > UINT32_MAX / sizeof *s->next)
      return false;
    Item *ni = malloc(next * sizeof *ni);
    if (!ni)
      return false;
    memcpy(ni, s->item, s->cap * sizeof *ni);
    uint32_t *nn = malloc(next * sizeof *nn);
    if (!nn) {
      free(ni);
      return false;
    }
    memcpy(nn, s->next, s->cap * sizeof *nn);
    if (s->item != s->init_item)
      free(s->item);
    if (s->next != s->init_next)
      free(s->next);
    s->item = ni;
    s->next = nn;
    s->cap = next;
  }
  if ((!s->bucket || 2 * (s->distinct + 1) > s->slots) && !scope_rehash(s))
    return false;
  unsigned k = s->count++;
  s->item[k] = item;
  s->next[k] = UINT32_MAX;
  unsigned at = name_hash(item.name) & (s->slots - 1);
  while (s->bucket[at].head && s->item[s->bucket[at].head - 1].name != item.name)
    at = (at + 1) & (s->slots - 1);
  if (!s->bucket[at].head) {
    s->bucket[at] = (ScopeSlot){k + 1, k};
    s->distinct++;
  } else {
    s->next[s->bucket[at].tail] = k;
    s->bucket[at].tail = k;
  }
  return true;
}
void scope_rebuild(Scope *s) {
  if (!s->slots)
    return;
  memset(s->bucket, 0, s->slots * sizeof *s->bucket);
  s->distinct = 0;
  for (unsigned k = 0; k < s->count; k++)
    s->next[k] = UINT32_MAX;
  for (unsigned k = 0; k < s->count; k++) {
    unsigned name = s->item[k].name;
    unsigned at = name_hash(name) & (s->slots - 1);
    while (s->bucket[at].head && s->item[s->bucket[at].head - 1].name != name)
      at = (at + 1) & (s->slots - 1);
    if (!s->bucket[at].head) {
      s->bucket[at] = (ScopeSlot){k + 1, k};
      s->distinct++;
    } else {
      s->next[s->bucket[at].tail] = k;
      s->bucket[at].tail = k;
    }
  }
}
void forget_scope(Scope *s) {
  if (s->item != s->init_item)
    free(s->item);
  if (s->next != s->init_next)
    free(s->next);
  if (s->bucket != s->init_bucket)
    free(s->bucket);
  *s = (Scope){0};
}
const Item *find_item(const Scope *s, unsigned visible, unsigned name,
                      unsigned kinds) {
  if (!s->slots || !visible || !s->count)
    return NULL;
  unsigned at = name_hash(name) & (s->slots - 1);
  for (; s->bucket[at].head; at = (at + 1) & (s->slots - 1)) {
    uint32_t k = s->bucket[at].head - 1;
    if (s->item[k].name != name)
      continue;
    for (; k < visible && k < s->count; k = s->next[k])
      if (kinds >> s->item[k].kind & 1)
        return &s->item[k];
    return NULL;
  }
  return NULL;
}
