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
#include "semantic.h"

#define PARSE_TREE_FILE "Parse Tree.txt"
#define SEMANTIC_TREE_FILE "Semantic Tree.txt"

/* ================================================================= */
/* PARSER DATA STRUCTURES                                            */
/* ================================================================= */

/* Holds the token cursor and the parser's diagnostics/recovery state. */
typedef struct {
    const Token *tokens;
    size_t count;
    size_t pos;
    int error_count;
    int panic_mode;
    int trace;
    int prompt_on_error;
    int stop_requested;
    int tree_error;
    SemanticNode *syntax_tree;
    SemanticNode *current_tree_node;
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

static void advance(Parser *p) {
    const Token *token;

    if (p->stop_requested) {
        return;
    }
    if (p->pos < p->count) {
        token = current(p);
        if (p->current_tree_node != NULL && !p->tree_error) {
            SemanticNode *terminal = semantic_terminal_create(
                dfa_token_kind_name(token->kind), token->lexeme,
                token->line, token->column);
            if (terminal == NULL ||
                !semantic_node_add_child(p->current_tree_node, terminal)) {
                semantic_tree_free(terminal);
                p->tree_error = 1;
                fprintf(stderr, "Unable to preserve parser structure: out of memory.\n");
            }
        }
        p->pos++;
        p->panic_mode = 0;
    }
    while (p->pos < p->count &&
          (p->tokens[p->pos].kind == TOKEN_KIND_LINE_COMMENT ||
           p->tokens[p->pos].kind == TOKEN_KIND_NOISE_WORD)) {
        p->pos++;
    }
}

static void trace_enter(Parser *p, const char *nonterminal) {
    if (!p->tree_error) {
        const Token *lookahead = current(p);
        SemanticNode *node = semantic_node_create(nonterminal);
        if (node == NULL ||
            (p->current_tree_node != NULL &&
             !semantic_node_add_child(p->current_tree_node, node))) {
            semantic_tree_free(node);
            p->tree_error = 1;
            fprintf(stderr, "Unable to preserve parser structure: out of memory.\n");
        } else if (p->current_tree_node == NULL) {
            if (p->syntax_tree == NULL) {
                p->syntax_tree = node;
            } else {
                semantic_tree_free(node);
                p->tree_error = 1;
                fprintf(stderr, "Unable to preserve parser structure: multiple roots.\n");
            }
        }
        if (!p->tree_error) {
            node->line = lookahead->line;
            node->column = lookahead->column;
            snprintf(node->lexeme, sizeof node->lexeme, "%s", lookahead->lexeme);
            p->current_tree_node = node;
        }
    }
    if (p->trace) {
        printf("  [ENTER] <%s> at Line %zu, Column %zu (Token: '%s')\n",
               nonterminal, current(p)->line, current(p)->column, current(p)->lexeme);
    }
}

static void trace_exit(Parser *p, const char *nonterminal) {
    if (!p->tree_error && p->current_tree_node != NULL) {
        if (strcmp(p->current_tree_node->symbol, nonterminal) == 0) {
            p->current_tree_node = p->current_tree_node->parent;
        } else {
            p->tree_error = 1;
            fprintf(stderr, "Unable to preserve parser structure: unbalanced grammar node.\n");
        }
    }
    if (p->trace) {
        printf("  [EXIT]  <%s>\n", nonterminal);
    }
}

/* ================================================================= */
/* ERROR DETECTION & PANIC-MODE RECOVERY                             */
/* ================================================================= */

static void syntax_error(Parser *p, const char *msg) {
    if (p->stop_requested || p->panic_mode) {
        return; /* Suppress diagnostics after the user requests quit. */
    }
    p->error_count++;
    p->panic_mode = 1;
    const Token *tok = current(p);
    fprintf(stderr, "Syntax Error [Line %zu, Column %zu] near '%s': %s\n",
            tok->line, tok->column, tok->lexeme, msg);
    if (p->current_tree_node != NULL && !p->tree_error) {
        SemanticNode *error_node = semantic_terminal_create(
            "SYNTAX_ERROR", msg, tok->line, tok->column);
        if (error_node == NULL ||
            !semantic_node_add_child(p->current_tree_node, error_node)) {
            semantic_tree_free(error_node);
            p->tree_error = 1;
            fprintf(stderr, "Unable to preserve syntax error in parser structure.\n");
        }
    }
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

static int is_phase_start(TokenKind k) {
    return k == TOKEN_KIND_RES_ORDER || k == TOKEN_KIND_RES_LUTO ||
           k == TOKEN_KIND_RES_HAIN  || k == TOKEN_KIND_RES_BAYAD;
}

static void synchronize(Parser *p) {
    p->panic_mode = 0;
    /* Skip malformed input until a boundary where parsing can resume. */
    while (current(p)->kind != TOKEN_KIND_EOF) {
        TokenKind k = current(p)->kind;
        /* Skip to likely statement/phase boundaries (synchronizing tokens). */
        if (k == TOKEN_KIND_TERMINATOR) {
            advance(p);
            return;
        }
        if (k == TOKEN_KIND_RBRACE || is_phase_start(k) || is_statement_start(k)) {
            return;
        }
        advance(p);
    }
}

/* Recover from a malformed block header up to '{', '}', or a phase boundary. */
static void synchronize_to_block(Parser *p) {
    p->panic_mode = 0;
    while (current(p)->kind != TOKEN_KIND_EOF) {
        TokenKind k = current(p)->kind;
        if (k == TOKEN_KIND_LBRACE || k == TOKEN_KIND_RBRACE || is_phase_start(k)) {
            return;
        }
        if (k == TOKEN_KIND_TERMINATOR) {
            advance(p);
            return;
        }
        advance(p);
    }
}

/* Finish a statement cleanly if an error left panic_mode active. */
static void finish_statement_recovery(Parser *p) {
    if (p->panic_mode) {
        synchronize(p);
    }
}

/* ================================================================= */
/* 1. PROGRAM STRUCTURE: grammar productions become parsing routines */
/* ================================================================= */

/* Braced blocks repeat statements until the closing brace. */
/* <block> -> "{" { <statement> } "}" (Sebesta Chapter 4 while loop) */
/* Parse the block body until its closing-brace lookahead. */
static void parse_block(Parser *p) {
    trace_enter(p, "block");
    expect(p, TOKEN_KIND_LBRACE, "Expected '{' to begin block.");
    /* This loop implements { <statement> }; stop at '}' or the next phase. */
    while (current(p)->kind != TOKEN_KIND_RBRACE &&
           current(p)->kind != TOKEN_KIND_EOF &&
           !is_phase_start(current(p)->kind)) {
        size_t previous_pos = p->pos;
        parse_statement(p);
        if (p->pos == previous_pos &&
            current(p)->kind != TOKEN_KIND_RBRACE &&
            current(p)->kind != TOKEN_KIND_EOF &&
            !is_phase_start(current(p)->kind)) {
            advance(p);
        }
    }
    expect(p, TOKEN_KIND_RBRACE, "Expected '}' to close block.");
    trace_exit(p, "block");
}

/* <order_phase> -> ORDER [ <noise> ] <block> */
static void parse_order_phase(Parser *p) {
    trace_enter(p, "order_phase");
    p->panic_mode = 0;
    expect(p, TOKEN_KIND_RES_ORDER, "Expected 'ORDER' phase.");
    if (p->panic_mode && current(p)->kind != TOKEN_KIND_LBRACE) {
        synchronize_to_block(p);
    }
    if (current(p)->kind == TOKEN_KIND_LBRACE || !is_phase_start(current(p)->kind)) {
        parse_block(p);
    }
    trace_exit(p, "order_phase");
}

/* <luto_phase> -> LUTO [ <noise> ] <block> */
static void parse_luto_phase(Parser *p) {
    trace_enter(p, "luto_phase");
    p->panic_mode = 0;
    expect(p, TOKEN_KIND_RES_LUTO, "Expected 'LUTO' phase.");
    if (p->panic_mode && current(p)->kind != TOKEN_KIND_LBRACE) {
        synchronize_to_block(p);
    }
    if (current(p)->kind == TOKEN_KIND_LBRACE || !is_phase_start(current(p)->kind)) {
        parse_block(p);
    }
    trace_exit(p, "luto_phase");
}

/* <hain_phase> -> HAIN [ <noise> ] <block> */
static void parse_hain_phase(Parser *p) {
    trace_enter(p, "hain_phase");
    p->panic_mode = 0;
    expect(p, TOKEN_KIND_RES_HAIN, "Expected 'HAIN' phase.");
    if (p->panic_mode && current(p)->kind != TOKEN_KIND_LBRACE) {
        synchronize_to_block(p);
    }
    if (current(p)->kind == TOKEN_KIND_LBRACE || !is_phase_start(current(p)->kind)) {
        parse_block(p);
    }
    trace_exit(p, "hain_phase");
}

/* <bayad_phase> -> BAYAD [ <noise> ] <block> */
static void parse_bayad_phase(Parser *p) {
    trace_enter(p, "bayad_phase");
    p->panic_mode = 0;
    expect(p, TOKEN_KIND_RES_BAYAD, "Expected 'BAYAD' phase.");
    if (p->panic_mode && current(p)->kind != TOKEN_KIND_LBRACE) {
        synchronize_to_block(p);
    }
    if (current(p)->kind == TOKEN_KIND_LBRACE || !is_phase_start(current(p)->kind)) {
        parse_block(p);
    }
    trace_exit(p, "bayad_phase");
}

/* ================================================================= */
/* 2. DECLARATIONS & ASSIGNMENT                                      */
/* ================================================================= */

/* <declarator> -> IDENTIFIER [ "=" <expr> ] */
static void parse_declarator(Parser *p) {
    trace_enter(p, "declarator");
    expect(p, TOKEN_KIND_IDENTIFIER, "Expected identifier in declaration.");
    /* '=' starts an initializer; ',' or '.' leaves it empty. */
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
    advance(p); /* consume type */
    parse_declarator(p);
    while (current(p)->kind == TOKEN_KIND_SEPARATOR) {
        advance(p); /* consume ',' */
        parse_declarator(p);
    }
    expect(p, TOKEN_KIND_TERMINATOR, "Expected '.' at end of declaration.");
    finish_statement_recovery(p);
    trace_exit(p, "declaration");
}

/* <assignment> -> IDENTIFIER "=" <expr> "." */
static void parse_assignment(Parser *p) {
    trace_enter(p, "assignment");
    expect(p, TOKEN_KIND_IDENTIFIER, "Expected identifier.");
    expect(p, TOKEN_KIND_ASSIGNMENT, "Expected '=' in assignment.");
    if (!p->panic_mode) {
        parse_expr(p);
    }
    expect(p, TOKEN_KIND_TERMINATOR, "Expected '.' at end of assignment.");
    finish_statement_recovery(p);
    trace_exit(p, "assignment");
}

/* ================================================================= */
/* 3. BUILT-IN METHOD CALLS                                          */
/* ================================================================= */

/* Input and built-in calls form data statements and expressions. */
/* <input_stmt> -> BASA "(" IDENTIFIER [ "," <expr> ] ")" "." */
static void parse_input_stmt(Parser *p) {
    trace_enter(p, "input_stmt");
    expect(p, TOKEN_KIND_KW_BASA, "Expected 'BASA'.");
    expect(p, TOKEN_KIND_LPAREN, "Expected '(' after 'BASA'.");
    if (!p->panic_mode) {
        expect(p, TOKEN_KIND_IDENTIFIER, "Expected an identifier as the input target.");
    }
    /* A comma introduces the optional prompt expression. */
    if (!p->panic_mode && current(p)->kind == TOKEN_KIND_SEPARATOR) {
        advance(p);
        parse_expr(p);
    }
    expect(p, TOKEN_KIND_RPAREN, "Expected ')' after input arguments.");
    expect(p, TOKEN_KIND_TERMINATOR, "Expected '.' at end of input statement.");
    finish_statement_recovery(p);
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
        if (current(p)->kind != TOKEN_KIND_LPAREN &&
            current(p)->kind != TOKEN_KIND_TERMINATOR &&
            current(p)->kind != TOKEN_KIND_EOF) {
            advance(p);
        }
    } else {
        advance(p);
    }
    expect(p, TOKEN_KIND_LPAREN, "Expected '(' after method name.");
    /* ')' selects the empty-argument form; otherwise parse arguments. */
    if (current(p)->kind != TOKEN_KIND_RPAREN) {
        parse_arg_list(p);
    }
    expect(p, TOKEN_KIND_RPAREN, "Expected ')' after method arguments.");
    trace_exit(p, "ulam_call");
}

/* <resibo_call> -> RESIBO ":" <resibo_method> "(" [ <arg_list> ] ")"
 * <output_stmt> -> RESIBO ":" ilimbag "(" [ <arg_list> ] ")" "."
 */
static void parse_resibo_call(Parser *p) {
    trace_enter(p, "resibo_call");
    expect(p, TOKEN_KIND_RES_RESIBO, "Expected 'RESIBO'.");
    expect(p, TOKEN_KIND_ACCESSOR, "Expected ':' after 'RESIBO'.");
    if (!is_resibo_method(current(p)->kind)) {
        syntax_error(p, "Expected valid RESIBO method (dagdag, bawas, kalkula, diskwento, bayaran, ilimbag, linisin, hatian).");
        if (current(p)->kind != TOKEN_KIND_LPAREN &&
            current(p)->kind != TOKEN_KIND_TERMINATOR &&
            current(p)->kind != TOKEN_KIND_EOF) {
            advance(p);
        }
    } else {
        advance(p);
    }
    expect(p, TOKEN_KIND_LPAREN, "Expected '(' after method name.");
    /* ')' selects the empty-argument form; otherwise parse arguments. */
    if (current(p)->kind != TOKEN_KIND_RPAREN) {
        parse_arg_list(p);
    }
    expect(p, TOKEN_KIND_RPAREN, "Expected ')' after method arguments.");
    trace_exit(p, "resibo_call");
}

/* <method_call> -> <ulam_call> | <resibo_call> */
/* ULAM and RESIBO select their respective call productions. */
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
    finish_statement_recovery(p);
    trace_exit(p, "method_stmt");
}

/* <data_stmt> -> <declaration> | <assignment> | <input_stmt> | <method_stmt> */
/* The optional data section dispatches these declarations and statements. */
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
/* The next token selects a data statement; ORDER ends this section. */
static void parse_data_section(Parser *p) {
    trace_enter(p, "data_section");
    /* Declarations, assignments, input, and built-in calls precede the phases. */
    while (is_type(current(p)->kind) ||
           current(p)->kind == TOKEN_KIND_IDENTIFIER ||
           current(p)->kind == TOKEN_KIND_KW_BASA ||
           current(p)->kind == TOKEN_KIND_RES_ULAM ||
           current(p)->kind == TOKEN_KIND_RES_RESIBO) {
        size_t previous_pos = p->pos;
        parse_data_stmt(p);
        if (p->pos == previous_pos && current(p)->kind != TOKEN_KIND_EOF) {
            advance(p);
        }
    }
    trace_exit(p, "data_section");
}

/* ================================================================= */
/* 4. CONTROL FLOW: choose alternatives using the current lookahead  */
/* ================================================================= */

/* Conditional, case, loop, jump, and null-statement productions. */
/* <if_stmt> -> KUNG <expr> <block> [ KUNDI ( <if_stmt> | <block> ) ] */
/* KUNDI selects the optional else branch; otherwise the if ends. */
static void parse_if_stmt(Parser *p) {
    trace_enter(p, "if_stmt");
    expect(p, TOKEN_KIND_KW_KUNG, "Expected 'KUNG'.");
    parse_expr(p);
    if (p->panic_mode && current(p)->kind != TOKEN_KIND_LBRACE) {
        synchronize_to_block(p);
    }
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
        advance(p);
    } else {
        syntax_error(p, "Expected a literal after 'KASO'.");
    }
    expect(p, TOKEN_KIND_ACCESSOR, "Expected ':' after case value.");
    if (p->panic_mode && current(p)->kind != TOKEN_KIND_LBRACE) {
        synchronize_to_block(p);
    }
    parse_block(p);
    trace_exit(p, "case_clause");
}

/* <default_clause> -> IBA ":" <block> */
static void parse_default_clause(Parser *p) {
    trace_enter(p, "default_clause");
    expect(p, TOKEN_KIND_KW_IBA, "Expected 'IBA'.");
    expect(p, TOKEN_KIND_ACCESSOR, "Expected ':' after 'IBA'.");
    if (p->panic_mode && current(p)->kind != TOKEN_KIND_LBRACE) {
        synchronize_to_block(p);
    }
    parse_block(p);
    trace_exit(p, "default_clause");
}

/* KASO repeats case clauses; IBA selects the optional final default. */
static void parse_case_stmt(Parser *p) {
    trace_enter(p, "case_stmt");
    expect(p, TOKEN_KIND_KW_PILI, "Expected 'PILI'.");
    expect(p, TOKEN_KIND_LPAREN, "Expected '(' after 'PILI'.");
    if (!p->panic_mode) {
        parse_expr(p);
    }
    expect(p, TOKEN_KIND_RPAREN, "Expected ')' after selector expression.");
    if (p->panic_mode && current(p)->kind != TOKEN_KIND_LBRACE) {
        synchronize_to_block(p);
    }
    expect(p, TOKEN_KIND_LBRACE, "Expected '{' before case clauses.");
    if (current(p)->kind != TOKEN_KIND_KW_KASO) {
        syntax_error(p, "Expected at least one 'KASO' clause.");
    }
    while (current(p)->kind == TOKEN_KIND_KW_KASO) {
        parse_case_clause(p);
    }
    /* IBA selects the optional default clause; '}' means none. */
    if (current(p)->kind == TOKEN_KIND_KW_IBA) {
        parse_default_clause(p);
    }
    expect(p, TOKEN_KIND_RBRACE, "Expected '}' after case clauses.");
    finish_statement_recovery(p);
    trace_exit(p, "case_stmt");
}

/* <while_loop> -> HABANG "(" <expr> ")" <block> */
static void parse_habang_loop(Parser *p) {
    trace_enter(p, "while_loop");
    expect(p, TOKEN_KIND_KW_HABANG, "Expected 'HABANG'.");
    expect(p, TOKEN_KIND_LPAREN, "Expected '(' after 'HABANG'.");
    parse_expr(p);
    expect(p, TOKEN_KIND_RPAREN, "Expected ')' after loop condition.");
    if (p->panic_mode && current(p)->kind != TOKEN_KIND_LBRACE) {
        synchronize_to_block(p);
    }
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
    if (!p->panic_mode) {
        parse_expr(p);
    }
    expect(p, TOKEN_KIND_RPAREN, "Expected ')' after loop condition.");
    finish_statement_recovery(p);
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
    /* HAKBANG adds a step; '{' means the step was omitted. */
    if (current(p)->kind == TOKEN_KIND_KW_HAKBANG) {
        advance(p);
        parse_expr(p);
    }
    if (p->panic_mode && current(p)->kind != TOKEN_KIND_LBRACE) {
        synchronize_to_block(p);
    }
    parse_block(p);
    trace_exit(p, "para_loop");
}

/* <loop_stmt> -> <while_loop> | <repeat_loop> | <para_loop> */
/* The loop's first token selects its loop production. */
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
    finish_statement_recovery(p);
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
    finish_statement_recovery(p);
    trace_exit(p, "null_stmt");
}

/*
 * Predictive alternative selection: each branch is selected from the
 * statement's first token (the lookahead), rather than backtracking.
 *
 * <statement> -> <declaration> | <assignment> | <input_stmt> | <method_stmt> | <if_stmt>
                | <case_stmt> | <loop_stmt> | <jump_stmt> | <null_stmt> */
/* The first lookahead token selects the statement production. */
/* Dispatch a statement production using its first token. */
static void parse_statement(Parser *p) {
    trace_enter(p, "statement");
    /* The first token identifies which statement production to parse. */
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

/* <primary> -> <literal> | IDENTIFIER | <method_call> | "(" <expr> ")" */
/* Literal, identifier, method, or parenthesis selects the primary form. */
static void parse_primary(Parser *p) {
    trace_enter(p, "primary");
    TokenKind k = current(p)->kind;
    if (is_literal(k) || k == TOKEN_KIND_IDENTIFIER) {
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

/* Right recursion gives exponentiation right associativity:
 * <power> -> <primary> [ "^" <power> ]
 */
static void parse_power(Parser *p) {
    trace_enter(p, "power");
    parse_primary(p);
    if (current(p)->kind == TOKEN_KIND_OP_POW) {
        advance(p);
        parse_power(p); /* Right-recursive call */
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

/* Expression parsing descends from logical OR down to primary. */
/* <expr> -> <or_expr> */
static void parse_expr(Parser *p) {
    trace_enter(p, "expr");
    parse_or_expr(p);
    trace_exit(p, "expr");
}

/* ================================================================= */
/* 6. PROGRAM ENTRY AND TOKEN-STREAM PIPELINE                         */
/* ================================================================= */

/* Parse optional data, required phases, trailing statements, then EOF. */
/* 6.1 Parse the required phases and ensure the input ends at EOF. */
/* <program> -> <data_section> <order_phase> <luto_phase> <hain_phase> <bayad_phase> [ { <statement> } ] */
/* Start production; its required phases are parsed in fixed order. */
static void parse_program(Parser *p) {
    trace_enter(p, "program");
    /* Parse the required phases in order, then allow optional trailing statements. */
    parse_data_section(p);
    parse_order_phase(p);
    parse_luto_phase(p);
    parse_hain_phase(p);
    parse_bayad_phase(p);

    /* Allow optional cleanup / trailing statements if present */
    while (is_statement_start(current(p)->kind)) {
        parse_statement(p);
    }

    expect(p, TOKEN_KIND_EOF, "Unexpected trailing tokens after program.");
    trace_exit(p, "program");
}

/* 6.2 Initialize parser state for the loaded token sequence. */
static void parser_init(Parser *p, const TokenList *list, int trace, int prompt_on_error) {
    /* Borrow the token array; the caller owns it until parsing finishes. */
    p->tokens = list->items;
    p->count = list->count;
    p->pos = 0;
    p->error_count = 0;
    p->panic_mode = 0;
    p->trace = trace;
    p->prompt_on_error = prompt_on_error;
    p->stop_requested = 0;
    p->tree_error = 0;
    p->syntax_tree = NULL;
    p->current_tree_node = NULL;
}

/* 6.3 Convert serialized token fields into parser values. */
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
    /* Reject signs and whitespace before conversion; token positions are unsigned decimals. */
    for (digit = text; *digit != '\0'; ++digit) {
        if (*digit < '0' || *digit > '9') return 0;
    }
    errno = 0;
    parsed = strtoull(text, &end, 10);
    /* Detect conversion overflow and values that cannot fit in size_t. */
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

/* 6.4 Load and validate the machine-readable stream appended by the lexer. */
static int load_token_stream(const char *path, TokenList *list) {
    FILE *input = fopen(path, "r");
    char line[1024];
    int found_begin = 0;
    int found_end = 0;

    if (input == NULL) {
        fprintf(stderr, "Cannot open lexer symbol table '%s': %s\n", path, strerror(errno));
        return 0;
    }

    /* Ignore the readable report; only records between the stream markers are tokens. */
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
        /* Split one record into token kind, source position, and encoded lexeme. */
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
        /* Each byte needs two hex digits, plus room for the decoded string terminator. */
        if ((hex_length % 2) != 0 || hex_length / 2 >= sizeof lexeme) {
            goto malformed_record;
        }
        /* Decode bytes so parser diagnostics can display the original lexeme. */
        for (i = 0; i < hex_length; i += 2) {
            int high = hex_value(hex_lexeme[i]);
            int low = hex_value(hex_lexeme[i + 1]);
            if (high < 0 || low < 0) goto malformed_record;
            lexeme[i / 2] = (char)((high << 4) | low);
        }
        lexeme[hex_length / 2] = '\0';

        {
            size_t previous_count = list->count;
            token_list_append(list, kind, lexeme, token_line, token_column);
            if (list->count == previous_count) {
                fprintf(stderr, "Out of memory loading token stream from '%s'.\n", path);
                fclose(input);
                return 0;
            }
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
    /* Reject truncated streams and streams that do not end with the lexer's EOF token. */
    if (!found_begin || !found_end || list->count == 0 ||
        list->items[list->count - 1].kind != TOKEN_KIND_EOF) {
        fprintf(stderr,
                "Lexer symbol table '%s' has no complete parser token stream. "
                "Run the lexer again to regenerate it.\n", path);
        return 0;
    }
    return 1;
}

typedef int (*TreePrintFn)(FILE *output, const SemanticNode *root);

static int write_tree_report(const char *path,
                             const char *label,
                             const char *success_label,
                             TreePrintFn printer,
                             const SemanticNode *root) {
    FILE *tree_output = fopen(path, "w");
    int write_succeeded;
    int close_succeeded;

    if (tree_output == NULL) {
        fprintf(stderr, "Cannot create %s report '%s': %s\n",
                label, path, strerror(errno));
        return 0;
    }
    write_succeeded = printer(tree_output, root);
    close_succeeded = fclose(tree_output) == 0;
    if (!write_succeeded) {
        fprintf(stderr, "Error writing %s report '%s'.\n", label, path);
    }
    if (!close_succeeded) {
        fprintf(stderr, "Error closing %s report '%s'.\n", label, path);
    }
    if (!write_succeeded || !close_succeeded) {
        return 0;
    }
    printf("%s written to '%s'.\n", success_label, path);
    return 1;
}

/* 6.5 Configure, run, and report syntax and semantic analysis. */
int main(int argc, char **argv) {
    int trace = 0;
    int prompt_on_error = 1;
    int syntax_only = 0;
    int show_parse_tree = 0;
    int semantic_failed = 0;
    int semantic_ran = 0;
    int show_semantic_tree = 0;
    int tree_write_failed = 0;
    const char *table_path = SYMBOL_TABLE_FILE;
    int table_path_set = 0;
    TokenList token_list;
    Parser p;
    int i;
    size_t token_index;
    size_t semantic_error_count = 0;

    /* 6.5.1 Select the report and optional parser modes. */
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--trace") == 0 || strcmp(argv[i], "-t") == 0) {
            trace = 1;
        } else if (strcmp(argv[i], "--no-prompt") == 0) {
            prompt_on_error = 0;
        } else if (strcmp(argv[i], "--syntax-only") == 0) {
            syntax_only = 1;
            show_parse_tree = 1;
        } else if (strcmp(argv[i], "--parse-tree") == 0) {
            show_parse_tree = 1;
        } else if (strcmp(argv[i], "--semantic-tree") == 0) {
            show_semantic_tree = 1;
        } else if (argv[i][0] != '-' && !table_path_set) {
            table_path = argv[i];
            table_path_set = 1;
        } else {
            fprintf(stderr,
                    "Usage: %s [symbol-table-file] [--trace] [--no-prompt] [--syntax-only] [--parse-tree] [--semantic-tree]\n",
                    argv[0]);
            return EXIT_FAILURE;
        }
    }

    if (syntax_only && show_semantic_tree) {
        fprintf(stderr, "Cannot combine --syntax-only and --semantic-tree.\n");
        return EXIT_FAILURE;
    }

    token_list_init(&token_list);
    /* 6.5.2 Load lexer tokens; the parser does not rescan the .rice source. */
    if (!load_token_stream(table_path, &token_list)) {
        token_list_free(&token_list);
        return EXIT_FAILURE;
    }

    /* 6.5.3 Refuse lexical errors before parsing grammar. */
    for (token_index = 0; token_index < token_list.count; ++token_index) {
        const Token *token = &token_list.items[token_index];
        if (token->kind == TOKEN_KIND_INVALID) {
            fprintf(stderr, "Cannot parse lexer output: lexical error at line %zu, column %zu: %s\n",
                    token->line, token->column, token->lexeme);
            token_list_free(&token_list);
            return EXIT_FAILURE;
        }
    }

    /* 6.5.4 Run recursive descent and summarize syntax diagnostics. */
    parser_init(&p, &token_list, trace, prompt_on_error);
    parse_program(&p);

    int had_error = (p.error_count > 0);
    if (!p.stop_requested) {
        if (p.tree_error || p.syntax_tree == NULL || p.current_tree_node != NULL) {
            fprintf(stderr, "%s cannot run because the parser structure is incomplete.\n",
                    syntax_only ? "Parse tree output" : "Semantic analysis");
            if (syntax_only) {
                tree_write_failed = 1;
            } else {
                semantic_failed = 1;
            }
        } else {
            if (show_parse_tree &&
                !write_tree_report(PARSE_TREE_FILE, "parse tree", "Parse tree",
                                   parse_tree_print, p.syntax_tree)) {
                tree_write_failed = 1;
            }
            if (!syntax_only && !had_error) {
                if (!semantic_analyze(p.syntax_tree, &semantic_error_count)) {
                    semantic_failed = 1;
                } else {
                    semantic_ran = 1;
                }
            }
        }
    }
    if (show_semantic_tree && semantic_ran &&
        !write_tree_report(SEMANTIC_TREE_FILE, "semantic tree", "Annotated parse tree",
                           semantic_tree_print, p.syntax_tree)) {
        semantic_failed = 1;
    }
    if (p.stop_requested) {
        fprintf(stderr, "Syntax analysis stopped at the user's request.\n");
    } else if (!had_error && !tree_write_failed && syntax_only) {
        printf("Syntax analysis completed successfully. Lexer symbol table '%s' is valid.\n",
               table_path);
    } else if (!had_error && !tree_write_failed && !semantic_failed && semantic_error_count == 0) {
        printf("Syntax and semantic analysis completed successfully. Lexer symbol table '%s' is valid.\n",
               table_path);
    } else if (had_error) {
        fprintf(stderr, "Syntax analysis completed with %d error(s).\n", p.error_count);
    } else if (semantic_error_count > 0) {
        fprintf(stderr, "Semantic analysis completed with %zu error(s).\n",
                semantic_error_count);
    }

    /* 6.5.5 Release the retained syntax tree and loaded tokens. */
    semantic_tree_free(p.syntax_tree);
    token_list_free(&token_list);
    return had_error || tree_write_failed || semantic_failed || semantic_error_count > 0
        ? EXIT_FAILURE : EXIT_SUCCESS;
}
