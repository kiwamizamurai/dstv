// Broadcast closed captions (ARIB STD-B24 caption data) as the tuner hands them out on its periodic data channel (mailbox 1406).
// Pure functions: parsing one reply, and turning the caption text (EUC-JP kanji/kana plus ARIB control codes) into lines of Shift-JIS.
#ifndef DSTV_CC_H
#define DSTV_CC_H
#include <stddef.h>
#include <stdint.h>

enum { CC_OK = 0, CC_ERR_SHORT, CC_ERR_HEADER, CC_ERR_LENGTH, CC_ERR_TYPE, CC_ERR_UNIT };

typedef struct {
    int is_statement;           // 1: caption statement (text may follow), 0: management data or anything without text
    const uint8_t *text;        // body of the first text data unit, inside the reply; NULL if there is none
    size_t text_len;
} cc_msg;

// Parses one reply (all bytes, starting with the 4-byte message header `34 06 LL LL`). Returns CC_OK or an error code.
int cc_parse(const uint8_t *reply, size_t len, cc_msg *out);

#define CC_LINES 3
#define CC_LINE_BYTES 44        // Shift-JIS bytes per line including the terminator (21 full-width characters)

typedef struct {
    uint8_t line[CC_LINES][CC_LINE_BYTES];
    unsigned len[CC_LINES];
    unsigned n;                 // lines in use; the last one is being filled
} cc_screen;

void cc_clear(cc_screen *s);
// Applies caption text: 0x0c clears the screen, 0x0d/0x0a start a new line, other control codes are skipped with their parameters,
// 0xA1.. pairs are JIS X 0208 in EUC form. Long lines wrap; only the last CC_LINES lines are kept.
void cc_apply(cc_screen *s, const uint8_t *text, size_t len);

#endif
