"""Reuse the bundled LibTomCrypt SHA-1 implementation for RFC 6455 only."""
from pathlib import Path
p=Path("work/standalone/Python-3.11.11/Modules/sha1module.c")
text=p.read_text()
types=text[text.index('#if SIZEOF_INT'):text.index('typedef struct {')]
body=text[text.index('/* ---',text.index('#include "clinic/sha1module.c.h"')):]
body=body[:body.index('typedef struct {')]
assert 'sha1_done(' in body and 'End of copied SHA1 code.' in body
Path('work/native/ws_sha.h').write_text('''#include <assert.h>
#include <stddef.h>
#define SIZEOF_INT __SIZEOF_INT__
#define Py_MIN(x,y) ((x)<(y)?(x):(y))
typedef ptrdiff_t Py_ssize_t;
'''+types+body)
