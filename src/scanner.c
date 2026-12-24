#include "tree_sitter/array.h"
#include "tree_sitter/parser.h"

#include <string.h>

enum TokenType {
    NEWLINE,
    INDENT,
    DEDENT,
    LAYOUT_START,
};

// indents[0] is the column of the outermost entities: a quasiquote body may be indented as a whole.
typedef Array(uint16_t) Scanner;

#define TAB_WIDTH 8

static inline void advance(TSLexer *lexer) { lexer->advance(lexer, false); }

static inline void skip(TSLexer *lexer) { lexer->advance(lexer, true); }

static uint16_t widen(uint16_t indent, uint16_t width) {
    return indent > UINT16_MAX - width ? UINT16_MAX : indent + width;
}

// Looks past blank and comment lines to the column of the first entity, consuming nothing.
static bool scan_layout_start(Scanner *scanner, TSLexer *lexer) {
    uint16_t column = 0;
    while (!lexer->eof(lexer)) {
        if (lexer->lookahead == ' ') {
            column = widen(column, 1);
            advance(lexer);
        } else if (lexer->lookahead == '\t') {
            column = widen(column, TAB_WIDTH);
            advance(lexer);
        } else if (lexer->lookahead == '\n' || lexer->lookahead == '\r' || lexer->lookahead == '\f') {
            column = 0;
            advance(lexer);
        } else if (lexer->lookahead == '#' || lexer->lookahead == '-') {
            while (lexer->lookahead != '\n' && !lexer->eof(lexer)) {
                advance(lexer);
            }
        } else {
            break;
        }
    }
    *array_get(scanner, 0) = column;
    lexer->result_symbol = LAYOUT_START;
    return true;
}

static bool scan(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    lexer->mark_end(lexer);

    if (valid_symbols[LAYOUT_START] && !valid_symbols[NEWLINE]) {
        return scan_layout_start(scanner, lexer);
    }

    bool found_end_of_line = false;
    uint16_t indent_length = 0;
    for (;;) {
        if (lexer->lookahead == '\n') {
            found_end_of_line = true;
            indent_length = 0;
            skip(lexer);
        } else if (lexer->lookahead == ' ') {
            indent_length = widen(indent_length, 1);
            skip(lexer);
        } else if (lexer->lookahead == '\r' || lexer->lookahead == '\f') {
            indent_length = 0;
            skip(lexer);
        } else if (lexer->lookahead == '\t') {
            indent_length = widen(indent_length, TAB_WIDTH);
            skip(lexer);
        } else if (lexer->eof(lexer)) {
            indent_length = 0;
            found_end_of_line = true;
            break;
        } else if (found_end_of_line && (lexer->lookahead == '#' || lexer->lookahead == '-')) {
            // Comment lines take no part in the layout: look past them to the next
            // line's indentation. mark_end above keeps them out of the token.
            if (lexer->lookahead == '-') {
                advance(lexer);
                if (lexer->lookahead != '-') {
                    break;
                }
            }
            while (lexer->lookahead != '\n' && !lexer->eof(lexer)) {
                advance(lexer);
            }
        } else {
            break;
        }
    }

    if (!found_end_of_line) {
        return false;
    }

    uint16_t current = *array_back(scanner);
    if (valid_symbols[INDENT] && indent_length > current && !lexer->eof(lexer)) {
        array_push(scanner, indent_length);
        lexer->result_symbol = INDENT;
        return true;
    }
    if ((valid_symbols[DEDENT] || !valid_symbols[NEWLINE]) && scanner->size > 1 &&
        (indent_length < current || lexer->eof(lexer))) {
        array_pop(scanner);
        lexer->result_symbol = DEDENT;
        return true;
    }
    if (valid_symbols[NEWLINE]) {
        lexer->result_symbol = NEWLINE;
        return true;
    }

    return false;
}

static void reset(Scanner *scanner) {
    array_clear(scanner);
    array_push(scanner, 0);
}

void *tree_sitter_haskell_persistent_external_scanner_create() {
    Scanner *scanner = ts_calloc(1, sizeof(Scanner));
    array_init(scanner);
    reset(scanner);
    return scanner;
}

bool tree_sitter_haskell_persistent_external_scanner_scan(void *payload, TSLexer *lexer, const bool *valid_symbols) {
    return scan(payload, lexer, valid_symbols);
}

unsigned tree_sitter_haskell_persistent_external_scanner_serialize(void *payload, char *buffer) {
    Scanner *scanner = payload;
    unsigned size = 0;
    for (uint32_t i = 0; i < scanner->size && size + 2 <= TREE_SITTER_SERIALIZATION_BUFFER_SIZE; ++i) {
        uint16_t indent = *array_get(scanner, i);
        buffer[size++] = (char)(indent & 0xff);
        buffer[size++] = (char)(indent >> 8);
    }
    return size;
}

void tree_sitter_haskell_persistent_external_scanner_deserialize(void *payload, const char *buffer, unsigned length) {
    Scanner *scanner = payload;
    if (length < 2) {
        reset(scanner);
        return;
    }
    array_clear(scanner);
    for (unsigned i = 0; i + 2 <= length; i += 2) {
        uint16_t indent = (uint16_t)((unsigned char)buffer[i] | ((unsigned char)buffer[i + 1] << 8));
        array_push(scanner, indent);
    }
}

void tree_sitter_haskell_persistent_external_scanner_destroy(void *payload) {
    Scanner *scanner = payload;
    array_delete(scanner);
    ts_free(scanner);
}
