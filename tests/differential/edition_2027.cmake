# The 2027 edition: break, continue and match. The expected output of
# tests/fixtures/edition_2027/control.ery is worked out by hand:
#   321          1, 2 and 3 of the colors, by 1, 10 and 100
#   10 20 30     0, one of 1 to 3, and another number
#   16 4         1+3+5+7, and the letters of "hola"
#   20 10        7, 6 and 7 bytes of text before the fifth turn; 1+3+6
set(work "${CMAKE_CURRENT_BINARY_DIR}/edition_2027")
file(REMOVE_RECURSE "${work}")
file(MAKE_DIRECTORY "${work}")
set(source "${root}/tests/fixtures/edition_2027/control.ery")
set(want "321\n10 20 30\n16 4\n20 10\n")

function(expect status pattern)
  execute_process(COMMAND "${cli}" ${ARGN} WORKING_DIRECTORY "${work}" TIMEOUT 60
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc STREQUAL status OR NOT "${out}${err}" MATCHES "${pattern}")
    message(FATAL_ERROR "${ARGN}: ${rc} wants ${status} ${pattern}\n${out}${err}")
  endif()
endfunction()

function(prints program)
  execute_process(COMMAND ${program} ${ARGN} WORKING_DIRECTORY "${work}" TIMEOUT 60
    RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
  if(NOT rc STREQUAL "0" OR NOT out STREQUAL want)
    message(FATAL_ERROR "${program}: ${rc}\n${out}${err}")
  endif()
endfunction()

prints("${cli}" run --edition 2027 "${source}")
if(native)
  expect(0 "" build "${source}" --backend c --app --out "${work}/by-c" --edition 2027)
  prints("${work}/by-c")
endif()
if(direct)
  expect(0 "" build "${source}" --host --app --edition 2027 --out "${work}/native")
  prints("${work}/native")
endif()

# A source that is refused, and with what.
function(refused code text)
  file(WRITE "${work}/refused.ery" "${text}")
  expect(1 "${code}" check refused.ery --edition 2027)
endfunction()
function(accepted edition text)
  file(WRITE "${work}/accepted.ery" "${text}")
  expect(0 "ok" check accepted.ery --edition ${edition})
endfunction()

refused(E248 "break\n")
refused(E248 "continue\n")
refused(E248 "def f()\n    break\nend\nwhile true\n    f()\nend\n")
set(two "enum C\n    A\n    B\nend\ndef main()\n    c = C.A\n    match c\n")
refused(E249 "${two}    case C.A\n        print(\"a\")\n    end\nend\n")
refused(E249 "x = 1\nmatch x\ncase 1\n    print(\"a\")\nend\n")
refused(E250 "x = 1\nmatch x\ncase 1, 1\n    print(\"a\")\nelse\nend\n")
refused(E250 "x = 1\nmatch x\ncase 1\ncase 1\nelse\nend\n")
refused(E250 "x = 1\ny = 1\nmatch x\ncase y\nelse\nend\n")
refused(E250 "x = 1\nmatch x\ncase 1 + 1\nelse\nend\n")
refused(E208 "x = 1\nmatch x\ncase true\nelse\nend\n")
refused(E208 "match true\ncase 1\nelse\nend\n")
refused(E212 "${two}    case C.A, C.B\n        print(\"a\")\n    else\n        print(\"b\")\n    end\nend\n")
refused(E212 "while true\n    break\n    print(\"a\")\nend\n")
refused(E102 "x = 1\nmatch x\nend\n")
refused(E226 "def eat(b: own Byte[])\n    _ = b.len\nend\ndef main()\n    b = own(Byte, 4)\n    while true\n        eat(move(b))\n        break\n    end\nend\n")
refused(E226 "def eat(b: own Byte[])\n    _ = b.len\nend\ndef main()\n    b = own(Byte, 4)\n    i = 0\n    while i < 2\n        i += 1\n        eat(move(b))\n        continue\n    end\nend\n")
refused(E210 "def main()\n    x: UInt\n    while true\n        x = 1\n        break\n    end\n    print(\"{x}\")\nend\n")

# The words are 2027's alone.
set(names "match = 1\ncase = 2\nbreak = 3\ncontinue = 4\nprint(\"{match + case + break + continue}\")\n")
accepted(2026 "${names}")
refused(E104 "${names}")

# The limits of one match: 64 values in a case, and arms nested as blocks are.
function(values n out)
  set(list 0)
  foreach(k RANGE 1 ${n})
    if(k LESS n)
      string(APPEND list ", ${k}")
    endif()
  endforeach()
  set(${out} "x = 1\nmatch x\ncase ${list}\nelse\nend\n" PARENT_SCOPE)
endfunction()
values(64 most)
accepted(2027 "${most}")
values(65 over)
refused(E002 "${over}")
function(arms n out)
  set(s "x = 1\nmatch x\n")
  foreach(k RANGE 1 ${n})
    string(APPEND s "case ${k}\n")
  endforeach()
  set(${out} "${s}else\nend\n" PARENT_SCOPE)
endfunction()
arms(16 few)
accepted(2027 "${few}")
arms(40 many)
refused(E002 "${many}")

# The formatter indents an arm once, and only in 2027.
file(WRITE "${work}/layout.ery" "x = 1\nmatch x\ncase 1\nwhile true\nbreak\nend\nelse\nprint(\"b\")\nend\n")
expect(0 "formatted" fmt layout.ery --edition 2027)
file(READ "${work}/layout.ery" laid)
if(NOT laid STREQUAL "x = 1\nmatch x\ncase 1\n    while true\n        break\n    end\nelse\n    print(\"b\")\nend\n")
  message(FATAL_ERROR "the layout:\n${laid}")
endif()

# Arrays of structs, and `match` on Text. Worked out by hand: the row with id
# 102 pays and totals 15; that row with 100 more is written to row 0; the last
# total is -1. So two rows are paid and the totals are 115, 10, 15 and -1.
set(source "${root}/tests/fixtures/edition_2027/tables.ery")
set(want "102 15 115 -1\n2 139 4 false\n200 404 201 405\n")
prints("${cli}" run "${source}")
if(native)
  expect(0 "" build "${source}" --backend c --app --out "${work}/tables-by-c")
  prints("${work}/tables-by-c")
endif()
if(direct)
  expect(0 "" build "${source}" --host --app --out "${work}/tables-native")
  prints("${work}/tables-native")
endif()

set(row "struct P\n    x: UInt\nend\nt = own(P, 2)\n")
file(WRITE "${work}/past.ery" "${row}print(\"{t[2].x}\")\n")
expect(121 "E403" run past.ery)
refused(E251 "${row}t.x = own(UInt, 0)\n")
refused(E251 "${row}t.len = 9\n")
refused(E219 "${row}print(\"{t[0].z}\")\n")
refused(E221 "enum E\n    A = 1\nend\nstruct U\n    e: E\nend\nt = own(U, 2)\n")
refused(E209 "struct P\n    x: UInt\nend\nconst t = own(P, 2)\nt[0] = P(x: 1)\n")
refused(E226 "struct P\n    x: UInt\nend\ndef eat(t: own P[])\nend\ndef main()\n    t = own(P, 1)\n    eat(move(t))\n    _ = t[0]\nend\n")
refused(E249 "m = \"a\"\nmatch m\ncase \"a\"\n    print(\"x\")\nend\n")
refused(E250 "m = \"a\"\nmatch m\ncase \"a\", \"\\x61\"\n    print(\"x\")\nelse\nend\n")
refused(E250 "m = \"a\"\nn = \"b\"\nmatch m\ncase n\n    print(\"x\")\nelse\nend\n")

# 2027 is what a file is that names no edition, and 2026 can still be named.
file(WRITE "${work}/plain.ery" "while true\n    break\nend\n")
expect(0 "ok" check plain.ery)
expect(1 "E204" check plain.ery --edition 2026)

# Lists, maps and Text in a row. The lines are worked out by hand: a map of four
# rows takes two keys, writes over one, fills, refuses a fifth, loses the key 7
# and puts its last row there.
set(source "${root}/tests/fixtures/edition_2027/collections.ery")
set(want "true\ntrue 2\n2 31 Ana María true false\ntrue true false\ntrue false 3 false\n2 13 dee\n2 dee\n9 bo\n1 c\n3 k0 2 6\n0 false\n")
prints("${cli}" run "${source}")
if(native)
  expect(0 "" build "${source}" --backend c --app --out "${work}/lists-by-c")
  prints("${work}/lists-by-c")
endif()
if(direct)
  expect(0 "" build "${source}" --host --app --out "${work}/lists-native")
  prints("${work}/lists-native")
endif()

set(user "struct U\n    id: UInt\n    name: Text\nend\nt = list(U, 2)\n")
file(WRITE "${work}/row.ery" "${user}print(\"{t[0].id}\")\n")
expect(121 "E403" run row.ery)
file(WRITE "${work}/gone.ery" "${user}t.remove(0)\n")
expect(121 "E403" run gone.ery)
# 129 bytes, one more than a row has for a Text.
string(REPEAT "x" 129 long)
file(WRITE "${work}/long.ery" "${user}_ = t.add(U(id: 1, name: \"a\"))\nt[0].name = \"${long}\"\n")
expect(121 "E401" run long.ery)
string(REPEAT "x" 128 most)
file(WRITE "${work}/room.ery" "${user}print(\"{t.add(U(id: 1, name: \"${most}\"))} {t.add(U(id: 2, name: \"${long}\"))} {t.len}\")\n")
expect(0 "true false 1" run room.ery)
refused(E251 "${user}t.id = own(UInt, 0)\n")
refused(E208 "struct B\n    on: Bool\nend\nt = map(B, 2)\n_ = t.find(true)\n")
refused(E216 "${user}_ = t.add(U(id: 1, name: \"a\"))\nx = t[0].name\nt.clear()\nprint(x)\n")

# Handler blocks. What they share is what main holds.
set(head "use web\ndef main()\n    seen = own(UInt, 1)\n    app = web.server()\n    app.get(\"/\") do req\n")
set(tail "    end\n    app.listen(8080)\nend\n")
file(WRITE "${work}/shared.ery" "${head}        seen[0] += 1\n        web.json(n: seen[0])\n${tail}")
expect(0 "ok" check shared.ery)
refused(E245 "${head}        seen[0] += 1\n${tail}")
refused(E245 "${head}        return\n${tail}")
refused(E248 "${head}        break\n${tail}")
refused(E226 "use web\ndef eat(v: own UInt[])\nend\ndef main()\n    seen = own(UInt, 1)\n    app = web.server()\n    app.get(\"/\") do req\n        eat(move(seen))\n        web.json(n: 1)\n${tail}")
refused(E245 "use web\ndef main()\n    app = web.server()\n    app.workers(2)\n    app.get(\"/\") do req\n        web.json(n: 1)\n${tail}")
refused(E207 "${head}        web.json(n: 1)\n    end\n    req = 1\n    app.get(\"/b\") do req\n        web.json(n: req)\n${tail}")

# Keys, columns and rows of Text. The lines of keys.ery are worked out by hand:
# every Text of three stays with its row; a key that `t[i].id =` or `t[i] = row`
# changes is found where it is and no longer where it was; and bump adds one to
# each of the counts 1 and 2.
set(source "${root}/tests/fixtures/edition_2027/keys.ery")
set(want "ana a@x first|bo b@xy|\n1 bo b@xy\ntrue false\nfalse true 1\nfalse 0\n2 dee\n3 2 0\ntrue\nfalse true\n0\n1 0\nfalse 1 2\n5 22 5\n4 0\n")
prints("${cli}" run "${source}")
prints("${cli}" run "${source}" --app) # in the interpreter
if(native)
  expect(0 "" build "${source}" --backend c --app --out "${work}/keys-by-c")
  prints("${work}/keys-by-c")
endif()
if(direct)
  expect(0 "" build "${source}" --host --app --out "${work}/keys-native")
  prints("${work}/keys-native")
endif()
# A row with Text that a name holds is stored, added and kept by its name.
file(WRITE "${work}/named.ery" "struct T\n    id: UInt\n    name: Text\nend\ndef main()\n    t = list(T, 2)\n    u = T(id: 1, name: copy(\"a\"))\n    _ = t.add(u)\n    _ = t.add(u)\n    t[1] = u\n    _ = t.put(u)\n    print(\"{t.len} {t[1].name} {u.name}\")\nend\n")
expect(0 "2 a a" run named.ery)
refused(E226 "struct T\n    id: UInt\n    name: Text\nend\ndef eat(u: T)\nend\ndef main()\n    t = list(T, 2)\n    u = T(id: 1, name: copy(\"a\"))\n    eat(move(u))\n    _ = t.add(u)\nend\n")

# A search indexes the rows that were added since the last one. Made again for
# each of them, the index of 3000 rows would pass the budget of the interpreter,
# which is `run --app`.
file(WRITE "${work}/many.ery" "struct R\n    id: UInt\nend\ndef main()\n    t = map(R, 3000)\n    found: UInt = 0\n    for i in 0..3000\n        _ = t.put(R(id: i))\n        if t.has(i)\n            found += 1\n        end\n    end\n    print(\"{found} {t.len}\")\nend\n")
expect(0 "3000 3000" run many.ery --app)

# A column is written only where the table can be, and that of the key never.
set(two "struct P\n    id: UInt\n    age: UInt\nend\ndef zap(v: mut UInt[])\n    v[0] = 9\nend\ndef main()\n")
refused(E225 "${two}    const t = own(P, 2)\n    zap(t.age)\nend\n")
refused(E225 "${two}    t = list(P, 2)\n    zap(t.id)\nend\n")
file(WRITE "${work}/own-column.ery" "${two}    t = own(P, 2)\n    zap(t.age)\n    print(\"{t[0].age} {t[1].age}\")\nend\n")
expect(0 "9 0" run own-column.ery)
# Not by a module of another edition either, which knows no tables.
file(WRITE "${work}/rows.ery" "pub struct P\n    id: UInt\nend\npub def made() -> own P[]\n    own(P, 2)\nend\n")
file(WRITE "${work}/other.ery" "import rows\n\nfn main() {\n    let mut t = rows::made()\n    t.id[1] = 5\n    t.id[1]\n}\n")
expect(1 "E219" run other.ery --app)

# A row holds no buffer but Text, and its fields can have any other name.
refused(E221 "struct U\n    id: UInt\n    data: own Byte[]\nend\nt = list(U, 2)\n")
refused(E221 "struct U\n    data: own Byte[]\nend\nt = own(U, 2)\n")

# A handler block ends in the region that it started in, is no part of a loop
# around `listen` and cannot listen itself.
set(head "use web\ndef main()\n    app = web.server()\n    app.get(\"/\") do req\n")
set(mid "        web.json(n: 1)\n    end\n")
file(WRITE "${work}/region.ery" "${head}        region\n            a = alloc(1)\n            _ = a.len\n        end\n${mid}    region\n        buf = alloc(8)\n        _ = buf.len\n        _ = app.listen(8080)\n    end\nend\n")
expect(0 "ok" check region.ery)
if(native)
  expect(0 "" build region.ery --backend c --app --allow-net --out "${work}/region-by-c")
endif()
if(direct)
  expect(0 "" build region.ery --host --app --allow-net --out "${work}/region-native")
endif()
set(looped "    while true\n        _ = app.listen(8080)\n    end\nend\n")
refused(E248 "${head}        break\n${mid}${looped}")
refused(E248 "${head}        continue\n${mid}${looped}")
file(WRITE "${work}/inner.ery" "${head}        while true\n            break\n        end\n${mid}${looped}")
expect(0 "ok" check inner.ery)
refused(E245 "${head}        _ = app.listen(8081)\n${mid}    app.listen(8080)\nend\n")

# The formatter sees a handler block whose first line has a comment.
file(WRITE "${work}/noted.ery" "use web\ndef main()\napp = web.server()\napp.get(\"/a-b\") do req # one # two\nweb.json(n: 1)\nend\napp.get(\"/\") do req # three\nweb.json(n: 1)\nend\napp.listen(8080)\nend\n")
expect(0 "formatted" fmt noted.ery --edition 2027)
file(READ "${work}/noted.ery" laid)
if(NOT laid STREQUAL "use web\ndef main()\n    app = web.server()\n    app.get(\"/a-b\") do req # one # two\n        web.json(n: 1)\n    end\n    app.get(\"/\") do req # three\n        web.json(n: 1)\n    end\n    app.listen(8080)\nend\n")
  message(FATAL_ERROR "the layout of a noted handler:\n${laid}")
endif()
