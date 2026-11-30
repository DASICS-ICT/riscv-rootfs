# Source and dependency provenance

The read-only source is `pcredemo@7fec8da1b596a4f169f88f87add6ed01069067d9`
from `/home/wushuang/kmh-dasics/NanhuV5-fdi-fpga-test/pcredemo`.
`main.c` retains the PCRE demonstration interface and output style, with rewritten
cross-domain calls, bounded input and validation of every returned range.
`link.ld` derives from the supplied linker script; its GNU copying notice remains.
The PCRE header retains its original copyright and BSD licence notice.

`dependencies.json` pins the exact SHA-256 of `libc.a`, `u_libc.a`, `u_libpcre.a`,
`crt1.o` and `include/pcre.h`. The archives are copied unchanged from the demo.
`crt1.o` is the explicit exception to excluding prebuilt object files: its exact
startup ABI is required by the supplied libc. No source repository, ELF, backup
archive or disassembly is vendored. Source-level reproducibility of these four
vendor binaries is outside this first port; it must not be inferred from a hash.

The supplied GNU libc archive has the GNU LGPL licensing obligations of its
upstream components; the archive is retained as a relinkable input. This port
does not claim to rebuild the supplied libc. PCRE retains its upstream BSD
licence. Toolchain/support library versions and executable hashes are recorded
in each build's `app/dependencies.json`, including both libgcc archives.

`prepare.py` removes the old `dasics_lib_call.o` only from a build copy of libc.
`entry.S` provides the replacement. The untrusted archives are transformed with
explicit `symbols.map` and `.pcre.u` section prefixes. The source archives are
never modified. All new sources and the exact inputs used for each candidate
are preserved under the dedicated top-level output directory.
