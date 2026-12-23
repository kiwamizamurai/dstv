// ARIB STD-B24 8-unit text (used by EIT event names) -> Shift-JIS.
#ifndef DSTV_ARIB_H
#define DSTV_ARIB_H
#include <stddef.h>
#include <stdint.h>

// Converts `n` bytes of ARIB text to NUL-terminated Shift-JIS in `out` (capacity `cap`, including the NUL).
// Handles the G0..G3 designations, locking/single shifts, kanji, alphanumerics, hiragana, katakana and
// JIS X 0201 katakana. Unsupported characters become '?'; control codes are skipped. Returns the output length.
size_t arib_to_sjis(const uint8_t *in, size_t n, uint8_t *out, size_t cap);

#endif
