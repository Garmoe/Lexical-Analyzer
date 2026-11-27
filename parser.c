/*
 * JAVArice Syntax Analyzer (Parser)
 * 
 * Based on Robert W. Sebesta, "Concepts of Programming Languages" (10th Edition),
 * Chapter 4: Lexical and Syntax Analysis (Recursive-Descent LL Parsing).
 *
 * Approach 1: Directly includes lexer.c without requiring header files.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PARSER_BUILD
#include "lexer.c"

#define PARSE_TREE_FILE "Parse-Tree"

/* ================================================================= */
/* PARSER DATA STRUCTURES                                            */
/* ================================================================= */

typedef struct {
    char *data;
    size_t len;
    size_t cap;
    int failed;
} TreeBuffer;

typedef struct {
    const Token *tokens;
    size_t count;
    size_t pos;
    int error_count;
    int panic_mode;
    int trace;
    int prompt_on_error;
    int stop_requested;
    TreeBuffer tree;
    TreeBuffer errors;
    int tree_depth;
} Parser;

/*
 * Recursive-descent structure: each parse_* routine implements a grammar
 * nonterminal; the routine calls mirror the grammar's production structure.
 */
static void parse_program(Parser *p);
static void parse_data_section(Parser *p);
static void parse_data_stmt(Parser *p);
static void parse_declaration(Parser *p);
static void parse_declarator(Parser *p);
static void parse_assignment(Parser *p);
static void parse_input_stmt(Parser *p);
static void parse_method_stmt(Parser *p);
static void parse_method_call(Parser *p);
static void parse_ulam_call(Parser *p);
static void parse_resibo_call(Parser *p);
static void parse_arg_list(Parser *p);
static void parse_order_phase(Parser *p);
static void parse_luto_phase(Parser *p);
static void parse_hain_phase(Parser *p);
static void parse_bayad_phase(Parser *p);
static void parse_block(Parser *p);
static void parse_statement(Parser *p);
static void parse_if_stmt(Parser *p);
static void parse_case_stmt(Parser *p);
static void parse_case_clause(Parser *p);
static void parse_default_clause(Parser *p);
static void parse_loop_stmt(Parser *p);
static void parse_habang_loop(Parser *p);
static void parse_repeat_loop(Parser *p);
static void parse_para_loop(Parser *p);
static void parse_jump_stmt(Parser *p);
static void parse_null_stmt(Parser *p);
static void parse_expr(Parser *p);
static void parse_or_expr(Parser *p);
static void parse_and_expr(Parser *p);
static void parse_equality(Parser *p);
static void parse_relational(Parser *p);
static void parse_additive(Parser *p);
static void parse_term(Parser *p);
static void parse_unary(Parser *p);
static void parse_power(Parser *p);
static void parse_primary(Parser *p);
static void parse_literal(Parser *p);

/* ================================================================= */
/* PARSE-TREE BUFFER HELPERS                                         */
/* ================================================================= */

static void tree_buf_init(TreeBuffer *buf) {
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
    buf->failed = 0;
}

static void tree_buf_free(TreeBuffer *buf) {
    free(buf->data);
    buf->data = NULL;
    buf->len = 0;
    buf->cap = 0;
}

static int tree_buf_reserve(TreeBuffer *buf, size_t extra) {
    size_t needed;
    size_t new_cap;
    char *resized;

    if (buf->failed) {
        return 0;
    }
    if (extra > ((size_t)-1) - buf->len - 1) {
        buf->failed = 1;
        return 0;
    }
    needed = buf->len + extra + 1;
    if (needed <= buf->cap) {
        return 1;
    }

    new_cap = buf->cap == 0 ? 1024 : buf->cap;
    while (new_cap < needed) {
        if (new_cap > ((size_t)-1) / 2) {
            new_cap = needed;
            break;
        }
        new_cap *= 2;
    }

    resized = realloc(buf->data, new_cap);
    if (resized == NULL) {
        buf->failed = 1;
        return 0;
    }
    buf->data = resized;
    buf->cap = new_cap;
    return 1;
}

static void tree_buf_append_char(TreeBuffer *buf, char c) {
    if (!tree_buf_reserve(buf, 1)) {
        return;
    }
    buf->data[buf->len++] = c;
    buf->data[buf->len] = '\0';
}

static void tree_buf_append_bytes(TreeBuffer *buf, const char *data, size_t len) {
    if (data == NULL || len == 0) {
        return;
    }
    if (!tree_buf_reserve(buf, len)) {
        return;
    }
    memcpy(buf->data + buf->len, data, len);
    buf->len += len;
    buf->data[buf->len] = '\0';
}

static void tree_buf_append_str(TreeBuffer *buf, const char *s) {
    if (s == NULL) {
        return;
    }
    tree_buf_append_bytes(buf, s, strlen(s));
}

static void tree_buf_append_indent(TreeBuffer *buf, int depth) {
    int i;
    for (i = 0; i < depth; ++i) {
        tree_buf_append_str(buf, "  ");
    }
}

static void tree_buf_append_escaped(TreeBuffer *buf, const char *s) {
    const unsigned char *u = (const unsigned char *)s;
    if (u == NULL) {
        return;
    }
    while (*u != '\0') {
        switch (*u) {
            case '"':  tree_buf_append_str(buf, "\\\""); break;
            case '\\': tree_buf_append_str(buf, "\\\\"); break;
            case '\n': tree_buf_append_str(buf, "\\n");  break;
            case '\r': tree_buf_append_str(buf, "\\r");  break;
            case '\t': tree_buf_append_str(buf, "\\t");  break;
            default:   tree_buf_append_char(buf, (char)*u); break;
        }
        ++u;
    }
}

static void tree_record_nonterminal(Parser *p, const char *name) {
    tree_buf_append_indent(&p->tree, p->tree_depth);
    tree_buf_append_char(&p->tree, '<');
    tree_buf_append_str(&p->tree, name);
    tree_buf_append_str(&p->tree, ">\n");
}

static void tree_record_terminal(Parser *p, const Token *tok) {
    if (tok == NULL || tok->kind == TOKEN_KIND_EOF) {
        return;
    }
    tree_buf_append_indent(&p->tree, p->tree_depth);
    tree_buf_append_str(&p->tree, dfa_token_kind_name(tok->kind));
    tree_buf_append_str(&p->tree, " \"");
    tree_buf_append_escaped(&p->tree, tok->lexeme);
    tree_buf_append_str(&p->tree, "\"\n");
}

static void buf_append_error_line(TreeBuffer *buf, int indent_depth, const Token *tok, const char *msg) {
    char prefix[96];
    snprintf(prefix, sizeof prefix, "ERROR [Line %zu, Column %zu] near \"",
             tok->line, tok->column);
    tree_buf_append_indent(buf, indent_depth);
    tree_buf_append_str(buf, prefix);
    tree_buf_append_escaped(buf, tok->lexeme);
    tree_buf_append_str(buf, "\": ");
    tree_buf_append_str(buf, msg);
    tree_buf_append_char(buf, '\n');
}

static void tree_record_error(Parser *p, const Token *tok, const char *msg) {
    buf_append_error_line(&p->tree, p->tree_depth, tok, msg);
}

static void symbol_table_record_error(Parser *p, const Token *tok, const char *msg) {
    buf_append_error_line(&p->errors, 0, tok, msg);
}

/* ================================================================= */
/* SINGLE-TOKEN LOOKAHEAD IN RECURSIVE-DESCENT PARSING                */
/* current() observes the lookahead; advance() consumes a terminal.  */
/* Comments and noise words are excluded from syntactic lookahead.   */
/* ================================================================= */

static const Token *current(Parser *p) {
    static const Token eof_tok = { TOKEN_KIND_EOF, "EOF", 0, 0 };
    if (p->stop_requested) {
        return &eof_tok;
    }
    while (p->pos < p->count &&
          (p->tokens[p->pos].kind == TOKEN_KIND_LINE_COMMENT ||
           p->tokens[p->pos].kind == TOKEN_KIND_NOISE_WORD)) {
        p->pos++;
    }
    if (p->pos < p->count) {
        return &p->tokens[p->pos];
    }
    if (p->count > 0) {
        return &p->tokens[p->count - 1]; /* TOKEN_KIND_EOF */
    }
    return &eof_tok;
}

static void skip_token(Parser *p) {
    if (p->stop_requested) {
        return;
    }
    if (p->pos < p->count) {
        p->pos++;
        p->panic_mode = 0;
    }
    while (p->pos < p->count &&
          (p->tokens[p->pos].kind == TOKEN_KIND_LINE_COMMENT ||
           p->tokens[p->pos].kind == TOKEN_KIND_NOISE_WORD)) {
        p->pos++;
    }
}

static void advance(Parser *p) {
    if (p->stop_requested) {
        return;
    }
    tree_record_terminal(p, current(p));
    skip_token(p);
}

static void trace_enter(Parser *p, const char *nonterminal) {
    if (p->trace) {
        printf("  [ENTER] <%s> at Line %zu, Column %zu (Token: '%s')\n",
               nonterminal, current(p)->line, current(p)->column, current(p)->lexeme);
    }
    tree_record_nonterminal(p, nonterminal);
    p->tree_depth++;
}

static void trace_exit(Parser *p, const char *nonterminal) {
    if (p->tree_depth > 0) {
        p->tree_depth--;
    }
    if (p->trace) {
        printf("  [EXIT]  <%s>\n", nonterminal);
    }
}

/* ================================================================= */
/* ERROR DETECTION & PANIC-MODE RECOVERY                             */
/* ================================================================= */

static void syntax_error(Parser *p, const char *msg) {
    if (p->panic_mode || p->stop_requested) return; /* Suppress cascaded error noise during recovery */
    p->error_count++;
    p->panic_mode = 1;
    const Token *tok = current(p);
    fprintf(stderr, "Syntax Error [Line %zu, Column %zu] near '%s': %s\n",
            tok->line, tok->column, tok->lexeme, msg);
    tree_record_error(p, tok, msg);
    symbol_table_record_error(p, tok, msg);
    if (p->prompt_on_error) {
        char response[64];
        fputs("Continue parsing? Press Enter to recover, or type q to quit: ", stderr);
        fflush(stderr);
        if (fgets(response, sizeof response, stdin) == NULL) {
            fputs("\nNo response available; continuing recovery.\n", stderr);
        } else if (response[0] == 'q' || response[0] == 'Q') {
            p->stop_requested = 1;
        }
    }
}

static void expect(Parser *p, TokenKind expected, const char *err_msg) {
    /* Match a terminal when it is the current lookahead. */
    if (current(p)->kind == expected) {
        advance(p);
    } else {
        syntax_error(p, err_msg);
    }
}

static int is_type(TokenKind k) {
    return k == TOKEN_KIND_KW_SALITA || k == TOKEN_KIND_KW_NUMERO ||
           k == TOKEN_KIND_KW_BUO    || k == TOKEN_KIND_KW_LETRA  ||
           k == TOKEN_KIND_KW_KUNDISYON;
}

static int is_resibo_method(TokenKind k) {
    return k == TOKEN_KIND_RES_DAGDAG    || k == TOKEN_KIND_RES_BAWAS     ||
           k == TOKEN_KIND_RES_KALKULA   || k == TOKEN_KIND_RES_DISKWENTO ||
           k == TOKEN_KIND_RES_BAYARAN   || k == TOKEN_KIND_RES_ILIMBAG   ||
           k == TOKEN_KIND_RES_LINISIN   || k == TOKEN_KIND_RES_HATIAN;
}

static int is_ulam_method(TokenKind k) {
    return k == TOKEN_KIND_RES_ILAGAY || k == TOKEN_KIND_RES_MERON ||
           k == TOKEN_KIND_RES_KUMUHA || k == TOKEN_KIND_RES_BAWAS;
}

static int is_literal(TokenKind k) {
    return k == TOKEN_KIND_BUO_LITERAL    || k == TOKEN_KIND_NUMERO_LITERAL ||
           k == TOKEN_KIND_SALITA_LITERAL || k == TOKEN_KIND_LETRA_LITERAL  ||
           k == TOKEN_KIND_RES_TAMA       || k == TOKEN_KIND_RES_MALI       ||
           k == TOKEN_KIND_KW_WALA;
}

static int is_statement_start(TokenKind k) {
    return is_type(k) || k == TOKEN_KIND_IDENTIFIER ||
           k == TOKEN_KIND_KW_BASA ||
           k == TOKEN_KIND_RES_ULAM || k == TOKEN_KIND_RES_RESIBO ||
           k == TOKEN_KIND_KW_KUNG  || k == TOKEN_KIND_KW_ULIT   ||
           k == TOKEN_KIND_KW_HABANG || k == TOKEN_KIND_KW_PARA  ||
           k == TOKEN_KIND_KW_PILI  ||
           k == TOKEN_KIND_KW_HINTO || k == TOKEN_KIND_KW_TULOY  ||
           k == TOKEN_KIND_KW_WALA  || k == TOKEN_KIND_RES_MALI  ||
           k == TOKEN_KIND_RES_TAMA;
}

static void synchronize(Parser *p) {
    p->panic_mode = 0;
    while (current(p)->kind != TOKEN_KIND_EOF) {
        /* Skip to likely statement/phase boundaries (synchronizing tokens). */
        if (current(p)->kind == TOKEN_KIND_TERMINATOR) {
            skip_token(p);
            return;
        }
        if (current(p)->kind == TOKEN_KIND_RBRACE) {
            return;
        }
        if (is_statement_start(current(p)->kind) ||
            current(p)->kind == TOKEN_KIND_RES_ORDER ||
            current(p)->kind == TOKEN_KIND_RES_LUTO  ||
            current(p)->kind == TOKEN_KIND_RES_HAIN  ||
            current(p)->kind == TOKEN_KIND_RES_BAYAD) {
            return;
        }
        skip_token(p);
    }
}

/* ================================================================= */
/* 1. PROGRAM STRUCTURE: grammar productions become parsing routines */
/* ================================================================= */

/* <block> -> "{" { <statement> } "}" (Sebesta Chapter 4 while loop) */
static void parse_block(Parser *p) {
    trace_enter(p, "block");
    expect(p, TOKEN_KIND_LBRACE, "Expected '{' to begin block.");
    while (current(p)->kind != TOKEN_KIND_RBRACE && current(p)->kind != TOKEN_KIND_EOF) {
        size_t previous_pos = p->pos;
        parse_statement(p);
        if (p->pos == previous_pos &&
            current(p)->kind != TOKEN_KIND_RBRACE &&
            current(p)->kind != TOKEN_KIND_EOF) {
            skip_token(p);
        }
    }
    expect(p, TOKEN_KIND_RBRACE, "Expected '}' to close block.");
    trace_exit(p, "block");
}

/* <order_phase> -> ORDER [ <noise> ] <block> */
static void parse_order_phase(Parser *p) {
    trace_enter(p, "order_phase");
    expect(p, TOKEN_KIND_RES_ORDER, "Expected 'ORDER' phase.");
    parse_block(p);
    trace_exit(p, "order_phase");
}

/* <luto_phase> -> LUTO [ <noise> ] <block> */
static void parse_luto_phase(Parser *p) {
    trace_enter(p, "luto_phase");
    expect(p, TOKEN_KIND_RES_LUTO, "Expected 'LUTO' phase.");
    parse_block(p);
    trace_exit(p, "luto_phase");
}

/* <hain_phase> -> HAIN [ <noise> ] <block> */
static void parse_hain_phase(Parser *p) {
    trace_enter(p, "hain_phase");
    expect(p, TOKEN_KIND_RES_HAIN, "Expected 'HAIN' phase.");
    parse_block(p);
    trace_exit(p, "hain_phase");
}

/* <bayad_phase> -> BAYAD [ <noise> ] <block> */
static void parse_bayad_phase(Parser *p) {
    trace_enter(p, "bayad_phase");
    expect(p, TOKEN_KIND_RES_BAYAD, "Expected 'BAYAD' phase.");
    parse_block(p);
    trace_exit(p, "bayad_phase");
}

/* ================================================================= */
/* 2. DECLARATIONS & ASSIGNMENT                                      */
/* ================================================================= */

/* <declarator> -> IDENTIFIER [ "=" <expr> ] */
static void parse_declarator(Parser *p) {
    trace_enter(p, "declarator");
    expect(p, TOKEN_KIND_IDENTIFIER, "Expected identifier in declaration.");
    if (current(p)->kind == TOKEN_KIND_ASSIGNMENT) {
        advance(p); /* consume '=' */
        parse_expr(p);
    }
    trace_exit(p, "declarator");
}

/* <declaration> -> <type> <declarator> { "," <declarator> } "." */
static void parse_declaration(Parser *p) {
    trace_enter(p, "declaration");
    if (!is_type(current(p)->kind)) {
        syntax_error(p, "Expected data type (SALITA, NUMERO, BUO, LETRA, KUNDISYON).");
        synchronize(p);
        trace_exit(p, "declaration");
        return;
    }
    trace_enter(p, "type");
    advance(p); /* consume type */
    trace_exit(p, "type");
    parse_declarator(p);
    while (current(p)->kind == TOKEN_KIND_SEPARATOR) {
        advance(p); /* consume ',' */
        parse_declarator(p);
    }
    expect(p, TOKEN_KIND_TERMINATOR, "Expected '.' at end of declaration.");
    trace_exit(p, "declaration");
}

/* <assignment> -> IDENTIFIER "=" <expr> "." */
static void parse_assignment(Parser *p) {
    trace_enter(p, "assignment");
    expect(p, TOKEN_KIND_IDENTIFIER, "Expected identifier.");
    expect(p, TOKEN_KIND_ASSIGNMENT, "Expected '=' in assignment.");
    parse_expr(p);
    expect(p, TOKEN_KIND_TERMINATOR, "Expected '.' at end of assignment.");
    trace_exit(p, "assignment");
}

/* ================================================================= */
/* 3. BUILT-IN METHOD CALLS                                          */
/* ================================================================= */

/* <input_stmt> -> BASA "(" IDENTIFIER [ "," <expr> ] ")" "." */
static void parse_input_stmt(Parser *p) {
    trace_enter(p, "input_stmt");
    expect(p, TOKEN_KIND_KW_BASA, "Expected 'BASA'.");
    expect(p, TOKEN_KIND_LPAREN, "Expected '(' after 'BASA'.");
    expect(p, TOKEN_KIND_IDENTIFIER, "Expected an identifier as the input target.");
    if (current(p)->kind == TOKEN_KIND_SEPARATOR) {
        advance(p);
        parse_expr(p);
    }
    expect(p, TOKEN_KIND_RPAREN, "Expected ')' after input arguments.");
    expect(p, TOKEN_KIND_TERMINATOR, "Expected '.' at end of input statement.");
    trace_exit(p, "input_stmt");
}

/* <arg_list> -> <expr> { "," <expr> } */
static void parse_arg_list(Parser *p) {
    trace_enter(p, "arg_list");
    parse_expr(p);
    while (current(p)->kind == TOKEN_KIND_SEPARATOR) {
        advance(p); /* consume ',' */
        parse_expr(p);
    }
    trace_exit(p, "arg_list");
}

/* <ulam_call> -> ULAM ":" <ulam_method> "(" [ <arg_list> ] ")" */
static void parse_ulam_call(Parser *p) {
    trace_enter(p, "ulam_call");
    expect(p, TOKEN_KIND_RES_ULAM, "Expected 'ULAM'.");
    expect(p, TOKEN_KIND_ACCESSOR, "Expected ':' after 'ULAM'.");
    if (!is_ulam_method(current(p)->kind)) {
        syntax_error(p, "Expected valid ULAM method (ilagay, meron, kumuha, bawas).");
    } else {
        advance(p);
    }
    expect(p, TOKEN_KIND_LPAREN, "Expected '(' after method name.");
    if (current(p)->kind != TOKEN_KIND_RPAREN) {
        parse_arg_list(p);
    }
    expect(p, TOKEN_KIND_RPAREN, "Expected ')' after method arguments.");
    trace_exit(p, "ulam_call");
}

/* <resibo_call> -> RESIBO ":" <resibo_method> "(" [ <arg_list> ] ")" */
static void parse_resibo_call(Parser *p) {
    trace_enter(p, "resibo_call");
    expect(p, TOKEN_KIND_RES_RESIBO, "Expected 'RESIBO'.");
    expect(p, TOKEN_KIND_ACCESSOR, "Expected ':' after 'RESIBO'.");
    if (!is_resibo_method(current(p)->kind)) {
        syntax_error(p, "Expected valid RESIBO method (dagdag, bawas, kalkula, diskwento, bayaran, ilimbag, linisin, hatian).");
    } else {
        advance(p);
    }
    expect(p, TOKEN_KIND_LPAREN, "Expected '(' after method name.");
    if (current(p)->kind != TOKEN_KIND_RPAREN) {
        parse_arg_list(p);
    }
    expect(p, TOKEN_KIND_RPAREN, "Expected ')' after method arguments.");
    trace_exit(p, "resibo_call");
}

/* <method_call> -> <ulam_call> | <resibo_call> */
static void parse_method_call(Parser *p) {
    trace_enter(p, "method_call");
    if (current(p)->kind == TOKEN_KIND_RES_ULAM) {
        parse_ulam_call(p);
    } else if (current(p)->kind == TOKEN_KIND_RES_RESIBO) {
        parse_resibo_call(p);
    } else {
        syntax_error(p, "Expected 'ULAM' or 'RESIBO'.");
    }
    trace_exit(p, "method_call");
}

/* <method_stmt> -> <method_call> "." */
static void parse_method_stmt(Parser *p) {
    trace_enter(p, "method_stmt");
    parse_method_call(p);
    expect(p, TOKEN_KIND_TERMINATOR, "Expected '.' at end of method statement.");
    trace_exit(p, "method_stmt");
}

/* <data_stmt> -> <declaration> | <assignment> | <input_stmt> | <method_stmt> */
static void parse_data_stmt(Parser *p) {
    trace_enter(p, "data_stmt");
    TokenKind k = current(p)->kind;
    if (is_type(k)) {
        parse_declaration(p);
    } else if (k == TOKEN_KIND_IDENTIFIER) {
        parse_assignment(p);
    } else if (k == TOKEN_KIND_KW_BASA) {
        parse_input_stmt(p);
    } else if (k == TOKEN_KIND_RES_ULAM || k == TOKEN_KIND_RES_RESIBO) {
        parse_method_stmt(p);
    } else {
        syntax_error(p, "Invalid statement in data section.");
        synchronize(p);
    }
    trace_exit(p, "data_stmt");
}

/* <data_section> -> { <data_stmt> } */
static void parse_data_section(Parser *p) {
    trace_enter(p, "data_section");
    while (is_type(current(p)->kind) ||
           current(p)->kind == TOKEN_KIND_IDENTIFIER ||
           current(p)->kind == TOKEN_KIND_KW_BASA ||
           current(p)->kind == TOKEN_KIND_RES_ULAM ||
           current(p)->kind == TOKEN_KIND_RES_RESIBO) {
        size_t previous_pos = p->pos;
        parse_data_stmt(p);
        if (p->pos == previous_pos && current(p)->kind != TOKEN_KIND_EOF) {
            skip_token(p);
        }
    }
    trace_exit(p, "data_section");
}

/* ================================================================= */
/* 4. CONTROL FLOW: choose alternatives using the current lookahead  */
/* ================================================================= */

/* <if_stmt> -> KUNG <expr> <block> [ KUNDI ( <if_stmt> | <block> ) ] */
static void parse_if_stmt(Parser *p) {
    trace_enter(p, "if_stmt");
    expect(p, TOKEN_KIND_KW_KUNG, "Expected 'KUNG'.");
    parse_expr(p);
    parse_block(p);
    if (current(p)->kind == TOKEN_KIND_KW_KUNDI) {
        advance(p); /* consume KUNDI */
        if (current(p)->kind == TOKEN_KIND_KW_KUNG) {
            parse_if_stmt(p);
        } else {
            parse_block(p);
        }
    }
    trace_exit(p, "if_stmt");
}

/* <case_stmt> -> PILI "(" <expr> ")" "{"
 *                <case_clause> { <case_clause> } [ <default_clause> ] "}"
 */
static void parse_case_clause(Parser *p) {
    trace_enter(p, "case_clause");
    expect(p, TOKEN_KIND_KW_KASO, "Expected 'KASO'.");
    if (is_literal(current(p)->kind)) {
        parse_literal(p);
    } else {
        syntax_error(p, "Expected a literal after 'KASO'.");
    }
    expect(p, TOKEN_KIND_ACCESSOR, "Expected ':' after case value.");
    parse_block(p);
    trace_exit(p, "case_clause");
}

/* <default_clause> -> IBA ":" <block> */
static void parse_default_clause(Parser *p) {
    trace_enter(p, "default_clause");
    expect(p, TOKEN_KIND_KW_IBA, "Expected 'IBA'.");
    expect(p, TOKEN_KIND_ACCESSOR, "Expected ':' after 'IBA'.");
    parse_block(p);
    trace_exit(p, "default_clause");
}

static void parse_case_stmt(Parser *p) {
    trace_enter(p, "case_stmt");
    expect(p, TOKEN_KIND_KW_PILI, "Expected 'PILI'.");
    expect(p, TOKEN_KIND_LPAREN, "Expected '(' after 'PILI'.");
    parse_expr(p);
    expect(p, TOKEN_KIND_RPAREN, "Expected ')' after selector expression.");
    expect(p, TOKEN_KIND_LBRACE, "Expected '{' before case clauses.");
    if (current(p)->kind != TOKEN_KIND_KW_KASO) {
        syntax_error(p, "Expected at least one 'KASO' clause.");
    }
    while (current(p)->kind == TOKEN_KIND_KW_KASO) {
        parse_case_clause(p);
    }
    if (current(p)->kind == TOKEN_KIND_KW_IBA) {
        parse_default_clause(p);
    }
    expect(p, TOKEN_KIND_RBRACE, "Expected '}' after case clauses.");
    trace_exit(p, "case_stmt");
}

/* <while_loop> -> HABANG "(" <expr> ")" <block> */
static void parse_habang_loop(Parser *p) {
    trace_enter(p, "while_loop");
    expect(p, TOKEN_KIND_KW_HABANG, "Expected 'HABANG'.");
    expect(p, TOKEN_KIND_LPAREN, "Expected '(' after 'HABANG'.");
    parse_expr(p);
    expect(p, TOKEN_KIND_RPAREN, "Expected ')' after loop condition.");
    parse_block(p);
    trace_exit(p, "while_loop");
}

/* <repeat_loop> -> ULIT <block> HABANG "(" <expr> ")" */
static void parse_repeat_loop(Parser *p) {
    trace_enter(p, "repeat_loop");
    expect(p, TOKEN_KIND_KW_ULIT, "Expected 'ULIT'.");
    parse_block(p);
    expect(p, TOKEN_KIND_KW_HABANG, "Expected 'HABANG' after the 'ULIT' block.");
    expect(p, TOKEN_KIND_LPAREN, "Expected '(' before the post-test condition.");
    parse_expr(p);
    expect(p, TOKEN_KIND_RPAREN, "Expected ')' after loop condition.");
    trace_exit(p, "repeat_loop");
}

/* <para_loop> -> PARA IDENTIFIER "=" <expr> HANGGANG <expr>
 *                [ HAKBANG <expr> ] <block>
 */
static void parse_para_loop(Parser *p) {
    trace_enter(p, "para_loop");
    expect(p, TOKEN_KIND_KW_PARA, "Expected 'PARA'.");
    expect(p, TOKEN_KIND_IDENTIFIER, "Expected loop variable after 'PARA'.");
    expect(p, TOKEN_KIND_ASSIGNMENT, "Expected '=' after loop variable.");
    parse_expr(p);
    expect(p, TOKEN_KIND_KW_HANGGANG, "Expected 'HANGGANG' after loop start.");
    parse_expr(p);
    if (current(p)->kind == TOKEN_KIND_KW_HAKBANG) {
        advance(p);
        parse_expr(p);
    }
    parse_block(p);
    trace_exit(p, "para_loop");
}

/* <loop_stmt> -> <while_loop> | <repeat_loop> | <para_loop> */
static void parse_loop_stmt(Parser *p) {
    trace_enter(p, "loop_stmt");
    if (current(p)->kind == TOKEN_KIND_KW_HABANG) {
        parse_habang_loop(p);
    } else if (current(p)->kind == TOKEN_KIND_KW_ULIT) {
        parse_repeat_loop(p);
    } else if (current(p)->kind == TOKEN_KIND_KW_PARA) {
        parse_para_loop(p);
    } else {
        syntax_error(p, "Expected 'HABANG', 'ULIT', or 'PARA' loop.");
    }
    trace_exit(p, "loop_stmt");
}

/* <jump_stmt> -> ( HINTO | TULOY ) "." */
static void parse_jump_stmt(Parser *p) {
    trace_enter(p, "jump_stmt");
    if (current(p)->kind == TOKEN_KIND_KW_HINTO || current(p)->kind == TOKEN_KIND_KW_TULOY) {
        advance(p);
    } else {
        syntax_error(p, "Expected 'HINTO' or 'TULOY'.");
    }
    expect(p, TOKEN_KIND_TERMINATOR, "Expected '.' after jump statement.");
    trace_exit(p, "jump_stmt");
}

/* <null_stmt> -> ( WALA | MALI | TAMA ) "." */
static void parse_null_stmt(Parser *p) {
    trace_enter(p, "null_stmt");
    if (current(p)->kind == TOKEN_KIND_KW_WALA ||
        current(p)->kind == TOKEN_KIND_RES_MALI ||
        current(p)->kind == TOKEN_KIND_RES_TAMA) {
        advance(p);
    } else {
        syntax_error(p, "Expected 'WALA', 'MALI', or 'TAMA'.");
    }
    expect(p, TOKEN_KIND_TERMINATOR, "Expected '.' after statement.");
    trace_exit(p, "null_stmt");
}

/*
 * Predictive alternative selection: each branch is selected from the
 * statement's first token (the lookahead), rather than backtracking.
 *
 * <statement> -> <declaration> | <assignment> | <input_stmt> | <method_stmt> | <if_stmt>
                | <case_stmt> | <loop_stmt> | <jump_stmt> | <null_stmt> */
static void parse_statement(Parser *p) {
    trace_enter(p, "statement");
    TokenKind k = current(p)->kind;
    if (is_type(k)) {
        parse_declaration(p);
    } else if (k == TOKEN_KIND_IDENTIFIER) {
        parse_assignment(p);
    } else if (k == TOKEN_KIND_KW_BASA) {
        parse_input_stmt(p);
    } else if (k == TOKEN_KIND_RES_ULAM || k == TOKEN_KIND_RES_RESIBO) {
        parse_method_stmt(p);
    } else if (k == TOKEN_KIND_KW_KUNG) {
        parse_if_stmt(p);
    } else if (k == TOKEN_KIND_KW_PILI) {
        parse_case_stmt(p);
    } else if (k == TOKEN_KIND_KW_ULIT || k == TOKEN_KIND_KW_HABANG ||
               k == TOKEN_KIND_KW_PARA) {
        parse_loop_stmt(p);
    } else if (k == TOKEN_KIND_KW_HINTO || k == TOKEN_KIND_KW_TULOY) {
        parse_jump_stmt(p);
    } else if (k == TOKEN_KIND_KW_WALA || k == TOKEN_KIND_RES_MALI || k == TOKEN_KIND_RES_TAMA) {
        parse_null_stmt(p);
    } else {
        syntax_error(p, "Expected a valid statement.");
        synchronize(p);
    }
    trace_exit(p, "statement");
}

/* ================================================================= */
/*
 * 5. EXPRESSIONS: precedence stratification
 * Each function handles one precedence level; calls descend from the
 * loosest-binding level (OR) to the tightest (primary).
 */
/* ================================================================= */

/* <literal> -> BUO_LITERAL | NUMERO_LITERAL | SALITA_LITERAL | LETRA_LITERAL | TAMA | MALI | WALA */
static void parse_literal(Parser *p) {
    trace_enter(p, "literal");
    if (is_literal(current(p)->kind)) {
        advance(p);
    } else {
        syntax_error(p, "Expected a literal.");
    }
    trace_exit(p, "literal");
}

/* <primary> -> <literal> | IDENTIFIER | <method_call> | "(" <expr> ")" */
static void parse_primary(Parser *p) {
    trace_enter(p, "primary");
    TokenKind k = current(p)->kind;
    if (is_literal(k)) {
        parse_literal(p);
    } else if (k == TOKEN_KIND_IDENTIFIER) {
        advance(p);
    } else if (k == TOKEN_KIND_RES_ULAM || k == TOKEN_KIND_RES_RESIBO) {
        parse_method_call(p);
    } else if (k == TOKEN_KIND_LPAREN) {
        advance(p);
        parse_expr(p);
        expect(p, TOKEN_KIND_RPAREN, "Expected ')' after expression.");
    } else {
        syntax_error(p, "Expected literal, identifier, method call, or '(' in expression.");
    }
    trace_exit(p, "primary");
}

/* Mutual recursion with <unary> gives right associativity and allows negated exponents:
 * <power> -> <primary> [ "^" <unary> ]
 */
static void parse_power(Parser *p) {
    trace_enter(p, "power");
    parse_primary(p);
    if (current(p)->kind == TOKEN_KIND_OP_POW) {
        advance(p);
        parse_unary(p); /* Right-recursive via <unary> -> <power> */
    }
    trace_exit(p, "power");
}

/* <unary> -> ( "!" | "-" ) <unary> | <power> */
static void parse_unary(Parser *p) {
    trace_enter(p, "unary");
    TokenKind k = current(p)->kind;
    if (k == TOKEN_KIND_LOGIC_NOT || k == TOKEN_KIND_OP_SUB) {
        advance(p);
        parse_unary(p);
    } else {
        parse_power(p);
    }
    trace_exit(p, "unary");
}

/*
 * Repetition loops encode left-associative operator chains without
 * left-recursive grammar rules:
 * <term> -> <unary> { ( "*" | "/" | "%" | "\" ) <unary> }
 */
static void parse_term(Parser *p) {
    trace_enter(p, "term");
    parse_unary(p);
    while (current(p)->kind == TOKEN_KIND_OP_MUL ||
           current(p)->kind == TOKEN_KIND_OP_DIV ||
           current(p)->kind == TOKEN_KIND_OP_MOD ||
           current(p)->kind == TOKEN_KIND_OP_INTDIV) {
        advance(p);
        parse_unary(p);
    }
    trace_exit(p, "term");
}

/* <additive> -> <term> { ( "+" | "-" ) <term> } (left-associative) */
static void parse_additive(Parser *p) {
    trace_enter(p, "additive");
    parse_term(p);
    while (current(p)->kind == TOKEN_KIND_OP_ADD ||
           current(p)->kind == TOKEN_KIND_OP_SUB) {
        advance(p);
        parse_term(p);
    }
    trace_exit(p, "additive");
}

/* <relational> -> <additive> { ( "<" | ">" | "<=" | ">=" ) <additive> }
 * The loop accepts repeated comparisons; semantic policy is not checked here.
 */
static void parse_relational(Parser *p) {
    trace_enter(p, "relational");
    parse_additive(p);
    while (current(p)->kind == TOKEN_KIND_REL_LT  ||
           current(p)->kind == TOKEN_KIND_REL_GT  ||
           current(p)->kind == TOKEN_KIND_REL_LTE ||
           current(p)->kind == TOKEN_KIND_REL_GTE) {
        advance(p);
        parse_additive(p);
    }
    trace_exit(p, "relational");
}

/* <equality> -> <relational> { ( "==" | "!=" | KATUMBAS ) <relational> } */
static void parse_equality(Parser *p) {
    trace_enter(p, "equality");
    parse_relational(p);
    while (current(p)->kind == TOKEN_KIND_REL_EQ  ||
           current(p)->kind == TOKEN_KIND_REL_NEQ ||
           current(p)->kind == TOKEN_KIND_RES_KATUMBAS) {
        advance(p);
        parse_relational(p);
    }
    trace_exit(p, "equality");
}

/* <and_expr> -> <equality> { "&&" <equality> } */
static void parse_and_expr(Parser *p) {
    trace_enter(p, "and_expr");
    parse_equality(p);
    while (current(p)->kind == TOKEN_KIND_LOGIC_AND) {
        advance(p);
        parse_equality(p);
    }
    trace_exit(p, "and_expr");
}

/* <or_expr> -> <and_expr> { "||" <and_expr> } */
static void parse_or_expr(Parser *p) {
    trace_enter(p, "or_expr");
    parse_and_expr(p);
    while (current(p)->kind == TOKEN_KIND_LOGIC_OR) {
        advance(p);
        parse_and_expr(p);
    }
    trace_exit(p, "or_expr");
}

/* <expr> -> <or_expr> */
static void parse_expr(Parser *p) {
    trace_enter(p, "expr");
    parse_or_expr(p);
    trace_exit(p, "expr");
}

/* ================================================================= */
/* 6. ENTRY POINT: start production and complete-input check          */
/* ================================================================= */

/* <program> -> <data_section> <order_phase> <luto_phase> <hain_phase> <bayad_phase> */
static void parse_program(Parser *p) {
    trace_enter(p, "program");
    parse_data_section(p);
    parse_order_phase(p);
    parse_luto_phase(p);
    parse_hain_phase(p);
    parse_bayad_phase(p);

    expect(p, TOKEN_KIND_EOF, "Unexpected trailing tokens after program.");
    trace_exit(p, "program");
}

static void parser_init(Parser *p, const TokenList *list, int trace, int prompt_on_error) {
    p->tokens = list->items;
    p->count = list->count;
    p->pos = 0;
    p->error_count = 0;
    p->panic_mode = 0;
    p->trace = trace;
    p->prompt_on_error = prompt_on_error;
    p->stop_requested = 0;
    tree_buf_init(&p->tree);
    tree_buf_init(&p->errors);
    p->tree_depth = 0;
}

static void parser_free(Parser *p) {
    tree_buf_free(&p->tree);
    tree_buf_free(&p->errors);
}

static int token_kind_from_name(const char *name, TokenKind *kind) {
    TokenKind candidate;
    for (candidate = TOKEN_KIND_ACCESSOR; candidate <= TOKEN_KIND_EOF; ++candidate) {
        if (strcmp(name, dfa_token_kind_name(candidate)) == 0) {
            *kind = candidate;
            return 1;
        }
    }
    return 0;
}

static int parse_size_field(const char *text, size_t *value) {
    char *end;
    unsigned long long parsed;
    const char *digit;

    if (text == NULL || *text == '\0') return 0;
    for (digit = text; *digit != '\0'; ++digit) {
        if (*digit < '0' || *digit > '9') return 0;
    }
    errno = 0;
    parsed = strtoull(text, &end, 10);
    if (errno != 0 || *end != '\0' || parsed > (unsigned long long)(size_t)-1) {
        return 0;
    }
    *value = (size_t)parsed;
    return 1;
}

static int hex_value(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static int load_token_stream(const char *path, TokenList *list) {
    FILE *input = fopen(path, "r");
    char line[1024];
    int found_begin = 0;
    int found_end = 0;

    if (input == NULL) {
        fprintf(stderr, "Cannot open lexer symbol table '%s': %s\n", path, strerror(errno));
        return 0;
    }

    while (fgets(line, sizeof line, input) != NULL) {
        size_t length = strlen(line);
        char *kind_field;
        char *line_field;
        char *column_field;
        char *hex_lexeme;
        char *separator;
        size_t token_line;
        size_t token_column;
        size_t hex_length;
        size_t i;
        char lexeme[sizeof list->items[0].lexeme];
        TokenKind kind;

        while (length > 0 && (line[length - 1] == '\n' || line[length - 1] == '\r')) {
            line[--length] = '\0';
        }
        if (!found_begin) {
            if (strcmp(line, "PARSER_TOKEN_STREAM_BEGIN") == 0) {
                found_begin = 1;
            }
            continue;
        }
        if (strcmp(line, "PARSER_TOKEN_STREAM_END") == 0) {
            found_end = 1;
            break;
        }

        kind_field = line;
        separator = strchr(kind_field, '|');
        if (separator == NULL) goto malformed_record;
        *separator = '\0';
        line_field = separator + 1;

        separator = strchr(line_field, '|');
        if (separator == NULL) goto malformed_record;
        *separator = '\0';
        column_field = separator + 1;

        separator = strchr(column_field, '|');
        if (separator == NULL) goto malformed_record;
        *separator = '\0';
        hex_lexeme = separator + 1;

        if (!token_kind_from_name(kind_field, &kind) ||
            !parse_size_field(line_field, &token_line) ||
            !parse_size_field(column_field, &token_column)) {
            goto malformed_record;
        }
        hex_length = strlen(hex_lexeme);
        if ((hex_length % 2) != 0 || hex_length / 2 >= sizeof lexeme) {
            goto malformed_record;
        }
        for (i = 0; i < hex_length; i += 2) {
            int high = hex_value(hex_lexeme[i]);
            int low = hex_value(hex_lexeme[i + 1]);
            if (high < 0 || low < 0) goto malformed_record;
            lexeme[i / 2] = (char)((high << 4) | low);
        }
        lexeme[hex_length / 2] = '\0';

        if (!token_list_append(list, kind, lexeme, token_line, token_column)) {
            fprintf(stderr, "Out of memory loading token stream from '%s'.\n", path);
            fclose(input);
            return 0;
        }
        continue;

malformed_record:
        fprintf(stderr, "Malformed parser token record in '%s'.\n", path);
        fclose(input);
        return 0;
    }

    if (ferror(input)) {
        fprintf(stderr, "Error reading lexer symbol table '%s'.\n", path);
        fclose(input);
        return 0;
    }
    if (fclose(input) != 0) {
        fprintf(stderr, "Error closing lexer symbol table '%s'.\n", path);
        return 0;
    }
    if (!found_begin || !found_end || list->count == 0 ||
        list->items[list->count - 1].kind != TOKEN_KIND_EOF) {
        fprintf(stderr,
                "Lexer symbol table '%s' has no complete parser token stream. "
                "Run the lexer again to regenerate it.\n", path);
        return 0;
    }
    return 1;
}

static int write_parse_tree_file(const char *path, const Parser *p) {
    FILE *out;

    if (p->tree.failed) {
        fprintf(stderr, "Out of memory building parse tree.\n");
        return 0;
    }

    out = fopen(path, "w");
    if (out == NULL) {
        fprintf(stderr, "Cannot open parse tree file '%s': %s\n", path, strerror(errno));
        return 0;
    }

    if (p->error_count == 0) {
        fprintf(out, "Syntax Analysis: ACCEPTED (0 errors)\n");
    } else {
        fprintf(out, "Syntax Analysis: REJECTED (%d %s)\n",
                p->error_count, p->error_count == 1 ? "error" : "errors");
    }
    fprintf(out, "Parse Tree (partial trees contain ERROR nodes)\n");

    if (p->tree.len > 0) {
        if (fwrite(p->tree.data, 1, p->tree.len, out) != p->tree.len) {
            fprintf(stderr, "Error writing parse tree to '%s'.\n", path);
            fclose(out);
            return 0;
        }
    }

    if (ferror(out)) {
        fprintf(stderr, "Error writing parse tree to '%s'.\n", path);
        fclose(out);
        return 0;
    }
    if (fclose(out) != 0) {
        fprintf(stderr, "Error closing parse tree file '%s'.\n", path);
        return 0;
    }
    return 1;
}

static int update_symbol_table_results(const char *path, const Parser *p) {
    FILE *in;
    FILE *out;
    TreeBuffer existing;
    char chunk[4096];
    size_t bytes_read;
    size_t pos = 0;
    size_t keep_len = 0;
    int found_begin = 0;
    int found_end = 0;
    int has_trailing_nl = 0;

    if (p->errors.failed) {
        fprintf(stderr, "Out of memory recording syntax analysis results.\n");
        return 0;
    }

    in = fopen(path, "r");
    if (in == NULL) {
        fprintf(stderr, "Cannot open lexer symbol table '%s': %s\n", path, strerror(errno));
        return 0;
    }

    tree_buf_init(&existing);
    while ((bytes_read = fread(chunk, 1, sizeof chunk, in)) > 0) {
        tree_buf_append_bytes(&existing, chunk, bytes_read);
        if (existing.failed) {
            break;
        }
    }
    if (ferror(in)) {
        fprintf(stderr, "Error reading lexer symbol table '%s'.\n", path);
        fclose(in);
        tree_buf_free(&existing);
        return 0;
    }
    if (fclose(in) != 0) {
        fprintf(stderr, "Error closing lexer symbol table '%s'.\n", path);
        tree_buf_free(&existing);
        return 0;
    }
    if (existing.failed) {
        fprintf(stderr, "Out of memory reading lexer symbol table '%s'.\n", path);
        tree_buf_free(&existing);
        return 0;
    }

    while (pos < existing.len) {
        size_t line_start = pos;
        size_t line_end;
        size_t cmp_len;

        while (pos < existing.len && existing.data[pos] != '\n') {
            pos++;
        }
        line_end = pos;
        if (pos < existing.len && existing.data[pos] == '\n') {
            pos++;
        }
        cmp_len = line_end - line_start;
        if (cmp_len > 0 && existing.data[line_start + cmp_len - 1] == '\r') {
            cmp_len--;
        }

        if (!found_begin) {
            if (cmp_len == sizeof("PARSER_TOKEN_STREAM_BEGIN") - 1 &&
                memcmp(existing.data + line_start, "PARSER_TOKEN_STREAM_BEGIN", cmp_len) == 0) {
                found_begin = 1;
            }
        } else if (cmp_len == sizeof("PARSER_TOKEN_STREAM_END") - 1 &&
                   memcmp(existing.data + line_start, "PARSER_TOKEN_STREAM_END", cmp_len) == 0) {
            found_end = 1;
            keep_len = pos;
            has_trailing_nl = (pos > line_end);
            break;
        }
    }

    if (!found_end) {
        fprintf(stderr, "Lexer symbol table '%s' is missing PARSER_TOKEN_STREAM_END.\n", path);
        tree_buf_free(&existing);
        return 0;
    }

    out = fopen(path, "w");
    if (out == NULL) {
        fprintf(stderr, "Cannot open lexer symbol table '%s' for update: %s\n", path, strerror(errno));
        tree_buf_free(&existing);
        return 0;
    }

    if (keep_len > 0 && fwrite(existing.data, 1, keep_len, out) != keep_len) {
        fprintf(stderr, "Error writing symbol table '%s'.\n", path);
        fclose(out);
        tree_buf_free(&existing);
        return 0;
    }
    tree_buf_free(&existing);

    if (!has_trailing_nl && fputc('\n', out) == EOF) {
        fprintf(stderr, "Error writing symbol table '%s'.\n", path);
        fclose(out);
        return 0;
    }

    if (fprintf(out, "\nSYNTAX ANALYSIS RESULTS\n") < 0) {
        fprintf(stderr, "Error writing syntax results to '%s'.\n", path);
        fclose(out);
        return 0;
    }
    if (p->error_count == 0) {
        if (fprintf(out, "Syntax Analysis: ACCEPTED (0 errors)\nNo syntax errors found.\n") < 0) {
            fprintf(stderr, "Error writing syntax results to '%s'.\n", path);
            fclose(out);
            return 0;
        }
    } else {
        if (fprintf(out, "Syntax Analysis: REJECTED (%d %s)\n",
                    p->error_count, p->error_count == 1 ? "error" : "errors") < 0) {
            fprintf(stderr, "Error writing syntax results to '%s'.\n", path);
            fclose(out);
            return 0;
        }
        if (p->errors.len > 0 && fwrite(p->errors.data, 1, p->errors.len, out) != p->errors.len) {
            fprintf(stderr, "Error writing syntax errors to '%s'.\n", path);
            fclose(out);
            return 0;
        }
    }
    if (p->stop_requested) {
        if (fprintf(out, "Parsing stopped early at the user's request.\n") < 0) {
            fprintf(stderr, "Error writing syntax status to '%s'.\n", path);
            fclose(out);
            return 0;
        }
    }

    if (ferror(out)) {
        fprintf(stderr, "Error writing syntax results to '%s'.\n", path);
        fclose(out);
        return 0;
    }
    if (fclose(out) != 0) {
        fprintf(stderr, "Error closing symbol table '%s'.\n", path);
        return 0;
    }
    return 1;
}

int main(int argc, char **argv) {
    int trace = 0;
    int prompt_on_error = 1;
    const char *table_path = SYMBOL_TABLE_FILE;
    const char *output_path = PARSE_TREE_FILE;
    int table_path_set = 0;
    TokenList token_list;
    Parser p;
    int i;
    size_t token_index;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--trace") == 0 || strcmp(argv[i], "-t") == 0) {
            trace = 1;
        } else if (strcmp(argv[i], "--no-prompt") == 0) {
            prompt_on_error = 0;
        } else if (strcmp(argv[i], "--output") == 0 || strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Usage: %s [symbol-table-file] [--trace] [--no-prompt] [--output <file>]\n", argv[0]);
                return EXIT_FAILURE;
            }
            output_path = argv[++i];
        } else if (!table_path_set) {
            table_path = argv[i];
            table_path_set = 1;
        } else {
            fprintf(stderr, "Usage: %s [symbol-table-file] [--trace] [--no-prompt] [--output <file>]\n", argv[0]);
            return EXIT_FAILURE;
        }
    }

    token_list_init(&token_list);
    if (!load_token_stream(table_path, &token_list)) {
        token_list_free(&token_list);
        return EXIT_FAILURE;
    }

    for (token_index = 0; token_index < token_list.count; ++token_index) {
        const Token *token = &token_list.items[token_index];
        if (token->kind == TOKEN_KIND_INVALID) {
            fprintf(stderr, "Cannot parse lexer output: lexical error at line %zu, column %zu: %s\n",
                    token->line, token->column, token->lexeme);
            token_list_free(&token_list);
            return EXIT_FAILURE;
        }
    }

    parser_init(&p, &token_list, trace, prompt_on_error);
    parse_program(&p);

    int write_ok = write_parse_tree_file(output_path, &p);
    int table_ok = update_symbol_table_results(table_path, &p);
    int had_error = (p.error_count > 0);
    if (!write_ok || !table_ok) {
        parser_free(&p);
        token_list_free(&token_list);
        return EXIT_FAILURE;
    }

    if (p.stop_requested) {
        fprintf(stderr, "Syntax analysis stopped at the user's request. Partial parse tree written to '%s' and syntax results appended to '%s'.\n",
                output_path, table_path);
    } else if (!had_error) {
        printf("Syntax analysis completed successfully. Lexer symbol table '%s' is syntactically valid.\n"
               "Parse tree written to '%s' and syntax results appended to '%s'.\n",
               table_path, output_path, table_path);
    } else {
        fprintf(stderr, "Syntax analysis completed with %d error(s). Parse tree written to '%s' and syntax results appended to '%s'.\n",
                p.error_count, output_path, table_path);
    }

    parser_free(&p);
    token_list_free(&token_list);
    return had_error ? EXIT_FAILURE : EXIT_SUCCESS;
}
