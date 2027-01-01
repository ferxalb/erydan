
A JSON API on port 8080 of this host, with two workers.

| Request | Answer |
| --- | --- |
| `GET /health` | `{"status":"ok"}` |
| `POST /notes` with `{"title":"..."}` | 201 and the note, or 422 |
| `GET /notes` | how many notes there are |
| `GET /notes/1` | the note, or 404 |

Notes are files `note-N` in this directory. A note is made once. This project
does not update or delete one, and does not force it to the disk, so a crash can
lose it or leave it short. A note that was cut inside a character, or a lookup
that fails, is answered with 500. The API has no authentication: add it before
you let others reach it.

| File | Holds |
| --- | --- |
| `src/main.ery` | the server and its routes |
| `src/notes.ery` | handlers and validation |
| `src/store.ery` | the files |
