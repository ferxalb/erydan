# ADR 043 · Accepted

Native programs for `x86_64-linux` find the addresses of names themselves. Extends [ADR 036](036-netx-on-linux.md), which left this for a decision of its own. TLS there is still not decided.

## Context

Such a program has no C library, so `netx::resolve` was E504 and a connection to a name was `Failed`. A program that used a name needed the C backend, a C compiler where it was built and a C library where it ran. The C backend refuses `std::random`, `std::time` and `std::config`, so a program could not have them and a name.

## Decision

* **The reader is Erydan.** tooling/erydan/resolver.ery writes the question and reads `/etc/hosts`, `/etc/resolv.conf` and the answers of the domain name system. All three are hostile bytes. It is machine code that passed the witness, has no operation on the host, and is linked into `libery_netx_linux.a`. In every build of Erydan it is machine code, as C made of a part needs a C library.
* **Files, sockets and time are runtime/netx/netx_names.c**, with the other files of that archive that call the kernel.
* **The order is that of C libraries without other services:** the file of hosts, then the servers of `resolv.conf` with its search list, `ndots`, `timeout` and `attempts`. `localhost` and what ends with it is this host and is never asked for elsewhere.
* **An answer counts only if** it comes from the address that was asked, to the port that the kernel gave, with the 16 random bits and the whole question as sent. An address counts only if it belongs to the name that was asked for or to one that the answer itself leads to from there. An answer that was cut is asked for again over TCP.
* **One kind of address does not wait long for the other.** Many networks drop questions for IPv6 addresses. Once one kind is there the other has 200 ms more, or half of the time that is left.
* **The order of the addresses is that of RFC 6724**, by what the kernel would send from, and resolver.ery computes it. Its rules on old addresses, mobility and tunnels need facts that only netlink gives, and the one of the longest prefix would undo the order that a server chose, so these are left out.
* **Everything ends.** A pointer in a name has to go back, a name has at most 127 labels, 16 names lead to each other at most and 16 addresses are kept. The deadline of the caller and a signal to stop end a wait within 50 ms.
* **Without a backend named a program is native unless it may use TLS.** What decides that is whether `main` reaches a setting of TLS or a connection whose flags are not known to be without it.

## Consequences

* A client or server without TLS needs no C compiler on Linux, whatever its host is.
* What a host finds by other means than these two files is not found: mDNS, LDAP, and modules of `nsswitch.conf`. `--backend c` has them by its C library.
* Nothing is kept from one look to the next, so each asks again. A local server of names can keep answers.
* An answer is as good as the server and the way to it. There is no DNSSEC and no encryption.

## Not chosen

* **The resolver of a C library in the file.** It loads shared libraries and needs what the entry of Erydan does not prepare.
* **A reader in C.** It would read hostile bytes in the one place that the witness does not see.
