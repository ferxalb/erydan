#ifndef ERYDAN_DRIVER_PROJECT_H
#define ERYDAN_DRIVER_PROJECT_H
/* What ery.toml says of a project. Its grammar is tooling/erydan/manifest.ery.
   Reading it runs nothing and opens no other file. */
#include "ambient.h"
enum { PATH_ROOM = 4096, CLASSIC_MODULES = 16 };
/* Tri-state permission cell from ery.toml (matches tooling/erydan/manifest.ery). */
enum { PERM_UNSET, PERM_DENY, PERM_ALLOW };
typedef struct {
  char name[65], version[40], entry[201];
  bool wasm; /* the target is the module, not a program */
  unsigned char files, net, store, random, time; /* PERM_* */
  char setting[SETTING_NAMES][SETTING_NAME_BYTES + 1]; /* and may ask for */
  unsigned settings;
  Edition edition;
  char classic[CLASSIC_MODULES][64];
  unsigned nclassic;
} Project;
/* Looks for ery.toml here and in the directories above, and makes the one that
   has it the working directory. False with E018 at a place of the manifest,
   whose text is then given and is the caller's, or with *text NULL if there is
   no manifest. */
bool open_project(Project *, unsigned char **text, size_t *bytes, Error *);
/* A kind of project: templates/NAME. */
typedef struct Starter Starter;
/* The kind of this name, or NULL. */
const Starter *starter_named(const char *name);
/* A line for each kind. */
void list_starters(FILE *);
/* A new project in the working directory. A file that is there stays as it is,
   but an ery.toml is refused. False if one cannot be written. */
bool write_project(const char *name, const Starter *);
/* The name of a directory as one of a project, or false. */
bool project_name(const char *from, char out[65]);
#endif
