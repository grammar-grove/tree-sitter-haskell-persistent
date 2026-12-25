#include "tree_sitter/array.h"
#include "tree_sitter/parser.h"

#include <string.h>
#include <wctype.h>

enum TokenType {
    NEWLINE,
    INDENT,
    DEDENT,
    LAYOUT_START,
    INTEGER_VALUE,
    FLOAT_VALUE,
    TEXT_VALUE,
    PARENTHETICAL,
    NAMED_KEY,
    ERROR_SENTINEL,
};

// indents[0] is the column of the outermost entities: a quasiquote body may be indented as a whole.
typedef Array(uint16_t) Scanner;

// Persistent counts a tab as one column.
#define TAB_WIDTH 1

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

static bool at_end_of_line(TSLexer *lexer) {
    return lexer->eof(lexer) || lexer->lookahead == '\n' || lexer->lookahead == '\r';
}

static bool is_blank(int32_t c) { return c == ' ' || c == '\t' || c == '\f'; }

// Consumes a string up to its closing quote; false when the line ends first.
static bool skip_quoted(TSLexer *lexer) {
    int32_t quote = lexer->lookahead;
    advance(lexer);
    while (!at_end_of_line(lexer)) {
        int32_t c = lexer->lookahead;
        advance(lexer);
        if (c == quote) {
            return true;
        }
        if (c == '\\' && !at_end_of_line(lexer)) {
            advance(lexer);
        }
    }
    return false;
}

// Consumes a balanced parenthesized run at any depth; parentheses inside strings do not count.
static bool skip_group(TSLexer *lexer) {
    uint32_t depth = 0;
    while (!at_end_of_line(lexer)) {
        if (lexer->lookahead == '"' || lexer->lookahead == '\'') {
            if (!skip_quoted(lexer)) {
                return false;
            }
            continue;
        }
        int32_t c = lexer->lookahead;
        advance(lexer);
        if (c == '(') {
            ++depth;
        } else if (c == ')' && --depth == 0) {
            return true;
        }
    }
    return false;
}

// -?digits(.digits)?([eE][+-]?digits)?, fed one character at a time.
typedef enum { NUM_START, NUM_SIGN, NUM_INT, NUM_DOT, NUM_FRACTION, NUM_E, NUM_E_SIGN, NUM_EXPONENT, NUM_NOT } Number;

static Number step_number(Number state, int32_t c) {
    bool digit = c >= '0' && c <= '9';
    bool part = digit || c == '_';
    switch (state) {
    case NUM_START:
        return digit ? NUM_INT : c == '-' ? NUM_SIGN : NUM_NOT;
    case NUM_SIGN:
        return digit ? NUM_INT : NUM_NOT;
    case NUM_INT:
        return part ? NUM_INT : c == '.' ? NUM_DOT : c == 'e' || c == 'E' ? NUM_E : NUM_NOT;
    case NUM_DOT:
        return part ? NUM_FRACTION : NUM_NOT;
    case NUM_FRACTION:
        return part ? NUM_FRACTION : c == 'e' || c == 'E' ? NUM_E : NUM_NOT;
    case NUM_E:
        return part ? NUM_EXPONENT : c == '+' || c == '-' ? NUM_E_SIGN : NUM_NOT;
    case NUM_E_SIGN:
    case NUM_EXPONENT:
        return part ? NUM_EXPONENT : NUM_NOT;
    default:
        return NUM_NOT;
    }
}

// The text right after `=`.
static bool scan_value(TSLexer *lexer) {
    lexer->result_symbol = TEXT_VALUE;
    if (lexer->lookahead == '"' || lexer->lookahead == '\'') {
        bool sql = lexer->lookahead == '\'';
        if (!skip_quoted(lexer)) {
            return false;
        }
        // an SQL literal, with `''` for a quote and an optional cast
        while (sql && lexer->lookahead == '\'') {
            if (!skip_quoted(lexer)) {
                return false;
            }
        }
        lexer->mark_end(lexer);
        if (sql && lexer->lookahead == ':') {
            advance(lexer);
            if (lexer->lookahead == ':') {
                advance(lexer);
                while (iswalnum(lexer->lookahead) || lexer->lookahead == '_' || lexer->lookahead == '[' ||
                       lexer->lookahead == ']') {
                    advance(lexer);
                }
                lexer->mark_end(lexer);
            }
        }
        return true;
    }

    Number number = NUM_START;
    bool empty = true;
    while (!at_end_of_line(lexer) && !is_blank(lexer->lookahead) && lexer->lookahead != ')') {
        empty = false;
        if (lexer->lookahead == '(') {
            number = NUM_NOT;
            if (!skip_group(lexer)) {
                // Rejecting would rescan the line from every later `=(`, which is quadratic. No rule accepts this
                // token, so it is still a parse error.
                lexer->mark_end(lexer);
                lexer->result_symbol = ERROR_SENTINEL;
                return true;
            }
            continue;
        }
        number = step_number(number, lexer->lookahead);
        advance(lexer);
    }
    lexer->mark_end(lexer);
    if (number == NUM_INT) {
        lexer->result_symbol = INTEGER_VALUE;
    } else if (number == NUM_FRACTION || number == NUM_EXPONENT) {
        lexer->result_symbol = FLOAT_VALUE;
    }
    return !empty;
}

static bool scan_named_key(TSLexer *lexer) {
    const char *word = lexer->lookahead == 's' ? "sql" : "constraint";
    for (; *word; ++word) {
        if (lexer->lookahead != *word) {
            return false;
        }
        advance(lexer);
    }
    lexer->mark_end(lexer);
    lexer->result_symbol = NAMED_KEY;
    return lexer->lookahead == '=';
}

static bool scan(Scanner *scanner, TSLexer *lexer, const bool *valid_symbols) {
    lexer->mark_end(lexer);

    if (valid_symbols[LAYOUT_START] && !valid_symbols[NEWLINE]) {
        return scan_layout_start(scanner, lexer);
    }

    if (!valid_symbols[ERROR_SENTINEL]) {
        if (valid_symbols[TEXT_VALUE] && !is_blank(lexer->lookahead) && !at_end_of_line(lexer)) {
            return scan_value(lexer);
        }
        if (valid_symbols[PARENTHETICAL] || valid_symbols[NAMED_KEY]) {
            while (is_blank(lexer->lookahead)) {
                skip(lexer);
            }
            if (valid_symbols[PARENTHETICAL] && lexer->lookahead == '(') {
                lexer->result_symbol = PARENTHETICAL;
                if (!skip_group(lexer)) {
                    return false;
                }
                lexer->mark_end(lexer);
                return true;
            }
            if (valid_symbols[NAMED_KEY] && (lexer->lookahead == 's' || lexer->lookahead == 'c')) {
                return scan_named_key(lexer);
            }
        }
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
