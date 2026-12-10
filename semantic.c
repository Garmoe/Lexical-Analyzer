#include "semantic.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SEMANTIC_SYMBOL_TABLE_FILE "Semantic Symbol Table.txt"

typedef enum {
    VAL_UNINITIALIZED,
    VAL_WALA,
    VAL_BUO,
    VAL_NUMERO,
    VAL_SALITA,
    VAL_LETRA,
    VAL_KUNDISYON,
    VAL_RUNTIME
} ValueState;

typedef struct {
    ValueState state;
    long long buo_val;
    double numero_val;
    int bool_val;
    char str_val[256];
} ConstValue;

typedef struct SemanticSymbol {
    char name[256];
    char scope_label[64];
    SemanticType type;
    size_t line;
    size_t column;
    int is_used;
    ConstValue initial_value;
    ConstValue current_value;
    struct SemanticSymbol *next;
} SemanticSymbol;

typedef struct SymbolRecord {
    char name[256];
    char scope_label[64];
    SemanticType type;
    size_t line;
    size_t column;
    int is_used;
    ConstValue initial_value;
    ConstValue final_value;
    struct SymbolRecord *next;
} SymbolRecord;

typedef struct SemanticScope {
    char label[64];
    struct SemanticScope *parent;
    SemanticSymbol *symbols;
} SemanticScope;

typedef struct {
    SemanticScope *scope;
    SymbolRecord *records_head;
    SymbolRecord *records_tail;
    size_t error_count;
    size_t warning_count;
    size_t loop_depth;
    size_t scope_counter;
    int failed;
} Analyzer;

typedef enum {
    PARAM_SALITA,
    PARAM_NUMERIC,
    PARAM_BUO,
    PARAM_NUMERO,
    PARAM_PRINTABLE
} ParameterType;

typedef struct {
    const char *object;
    const char *method_token;
    const char *method_name;
    const ParameterType *parameters;
    size_t parameter_count;
    size_t minimum_arguments;
    size_t maximum_arguments;
    int variadic;
    ParameterType variadic_parameter;
    SemanticType result_type;
    int defined;
} MethodSignature;

static const ParameterType ilagay_parameters[] = {
    PARAM_SALITA, PARAM_NUMERO
};
static const ParameterType one_salita_parameter[] = {
    PARAM_SALITA
};
static const ParameterType salita_numeric_parameters[] = {
    PARAM_SALITA, PARAM_NUMERIC
};
static const ParameterType one_buo_parameter[] = {
    PARAM_BUO
};
static const ParameterType diskwento_parameters[] = {
    PARAM_NUMERO
};
static const ParameterType bayaran_parameters[] = {
    PARAM_NUMERO
};

static const MethodSignature method_signatures[] = {
    {"ULAM", "RES_ilagay", "ilagay", ilagay_parameters, 2, 2, 2,
     0, PARAM_PRINTABLE, TYPE_NO_VALUE, 1},
    {"ULAM", "RES_meron", "meron", one_salita_parameter, 1, 1, 1,
     0, PARAM_PRINTABLE, TYPE_KUNDISYON, 1},
    {"ULAM", "RES_kumuha", "kumuha", one_salita_parameter, 1, 1, 1,
     0, PARAM_PRINTABLE, TYPE_NUMERO, 1},
    {"ULAM", "RES_bawas", "bawas", salita_numeric_parameters, 2, 2, 2,
     0, PARAM_PRINTABLE, TYPE_NO_VALUE, 1},
    {"RESIBO", "RES_dagdag", "dagdag", salita_numeric_parameters, 2, 2, 2,
     0, PARAM_PRINTABLE, TYPE_NO_VALUE, 1},
    {"RESIBO", "RES_bawas", "bawas", salita_numeric_parameters, 1, 1, 2,
     0, PARAM_PRINTABLE, TYPE_NO_VALUE, 1},
    {"RESIBO", "RES_kalkula", "kalkula", NULL, 0, 0, 0,
     0, PARAM_PRINTABLE, TYPE_NO_VALUE, 1},
    {"RESIBO", "RES_diskwento", "diskwento", diskwento_parameters, 1, 1, 1,
     0, PARAM_PRINTABLE, TYPE_NO_VALUE, 1},
    {"RESIBO", "RES_bayaran", "bayaran", bayaran_parameters, 1, 1, 1,
     0, PARAM_PRINTABLE, TYPE_NUMERO, 1},
    {"RESIBO", "RES_ilimbag", "ilimbag", NULL, 0, 0, 1,
     0, PARAM_PRINTABLE, TYPE_NO_VALUE, 1},
    {"RESIBO", "RES_linisin", "linisin", NULL, 0, 0, 0,
     0, PARAM_PRINTABLE, TYPE_NO_VALUE, 1},
    {"RESIBO", "RES_hatian", "hatian", one_buo_parameter, 1, 1, 1,
     0, PARAM_PRINTABLE, TYPE_NUMERO, 1}
};

static void copy_text(char *destination, size_t size, const char *source) {
    if (size == 0) return;
    if (source == NULL) source = "";
    snprintf(destination, size, "%s", source);
}

static int token_is(const char *token_kind, const char *name) {
    if (strncmp(token_kind, "TOKEN_", 6) == 0) {
        token_kind += 6;
    }
    return strcmp(token_kind, name) == 0;
}

SemanticNode *semantic_node_create(const char *symbol) {
    SemanticNode *node = (SemanticNode *)calloc(1, sizeof *node);
    if (node != NULL) {
        copy_text(node->symbol, sizeof node->symbol, symbol);
    }
    return node;
}

SemanticNode *semantic_terminal_create(const char *token_kind,
                                       const char *lexeme,
                                       size_t line,
                                       size_t column) {
    SemanticNode *node = semantic_node_create(NULL);
    if (node == NULL) return NULL;
    node->is_terminal = 1;
    copy_text(node->token_kind, sizeof node->token_kind, token_kind);
    copy_text(node->lexeme, sizeof node->lexeme, lexeme);
    node->line = line;
    node->column = column;
    return node;
}

int semantic_node_add_child(SemanticNode *parent, SemanticNode *child) {
    SemanticNode **children;
    size_t capacity;

    if (parent == NULL || child == NULL || child->parent != NULL) return 0;
    if (parent->child_count == parent->child_capacity) {
        if (parent->child_capacity == 0) {
            capacity = 4;
        } else {
            if (parent->child_capacity > (size_t)-1 / 2) return 0;
            capacity = parent->child_capacity * 2;
        }
        if (capacity > (size_t)-1 / sizeof *parent->children) return 0;
        children = (SemanticNode **)realloc(parent->children,
                                             capacity * sizeof *parent->children);
        if (children == NULL) return 0;
        parent->children = children;
        parent->child_capacity = capacity;
    }
    child->parent = parent;
    parent->children[parent->child_count++] = child;
    return 1;
}

void semantic_tree_free(SemanticNode *node) {
    size_t i;
    if (node == NULL) return;
    for (i = 0; i < node->child_count; ++i) {
        semantic_tree_free(node->children[i]);
    }
    free(node->children);
    free(node);
}

static const char *type_name(SemanticType type) {
    switch (type) {
        case TYPE_NO_VALUE: return "no value";
        case TYPE_WALA: return "WALA";
        case TYPE_BUO: return "BUO";
        case TYPE_NUMERO: return "NUMERO";
        case TYPE_SALITA: return "SALITA";
        case TYPE_LETRA: return "LETRA";
        case TYPE_KUNDISYON: return "KUNDISYON";
        default: return "unknown";
    }
}

static void format_const_value(const ConstValue *val, char *buf, size_t size) {
    switch (val->state) {
        case VAL_UNINITIALIZED:
            snprintf(buf, size, "<uninitialized>");
            break;
        case VAL_WALA:
            snprintf(buf, size, "WALA");
            break;
        case VAL_BUO:
            snprintf(buf, size, "%lld", val->buo_val);
            break;
        case VAL_NUMERO:
            snprintf(buf, size, "%.4f", val->numero_val);
            break;
        case VAL_SALITA:
        case VAL_LETRA:
            snprintf(buf, size, "%s", val->str_val);
            break;
        case VAL_KUNDISYON:
            snprintf(buf, size, "%s", val->bool_val ? "TAMA" : "MALI");
            break;
        case VAL_RUNTIME:
        default:
            snprintf(buf, size, "<runtime>");
            break;
    }
}

static int print_indent(FILE *output, size_t depth) {
    size_t i;
    for (i = 0; i < depth; ++i) {
        if (fputs("  ", output) == EOF) return 0;
    }
    return 1;
}

static int print_escaped_lexeme(FILE *output, const char *lexeme) {
    const unsigned char *character = (const unsigned char *)lexeme;
    if (fputc('"', output) == EOF) return 0;
    for (; *character != '\0'; ++character) {
        if (*character == '\\' || *character == '"') {
            if (fputc('\\', output) == EOF || fputc(*character, output) == EOF) return 0;
        } else if (*character == '\n') {
            if (fputs("\\n", output) == EOF) return 0;
        } else if (*character == '\r') {
            if (fputs("\\r", output) == EOF) return 0;
        } else if (*character == '\t') {
            if (fputs("\\t", output) == EOF) return 0;
        } else if (*character < 0x20 || *character == 0x7f) {
            if (fprintf(output, "\\x%02X", (unsigned int)*character) < 0) return 0;
        } else if (fputc(*character, output) == EOF) {
            return 0;
        }
    }
    return fputc('"', output) != EOF;
}

static int print_tree_node(FILE *output,
                           const SemanticNode *node,
                           size_t depth) {
    size_t i;
    if (!print_indent(output, depth)) return 0;

    if (node->is_terminal) {
        if (fprintf(output, "[%s ", node->token_kind) < 0 ||
            !print_escaped_lexeme(output, node->lexeme)) {
            return 0;
        }
        if (node->has_semantic_type &&
            fprintf(output, " : %s", type_name(node->semantic_type)) < 0) {
            return 0;
        }
        if (fprintf(output, " @%zu:%zu]\n", node->line, node->column) < 0) {
            return 0;
        }
    } else {
        if (fprintf(output, "<%s>", node->symbol) < 0) return 0;
        if (node->has_semantic_type &&
            fprintf(output, " [type=%s]", type_name(node->semantic_type)) < 0) {
            return 0;
        }
        if (fputc('\n', output) == EOF) return 0;
    }

    for (i = 0; i < node->child_count; ++i) {
        if (!print_tree_node(output, node->children[i], depth + 1)) return 0;
    }
    return 1;
}

static int print_tree_report(FILE *output,
                             const char *header,
                             const SemanticNode *root) {
    if (output == NULL || root == NULL) return 0;
    if (fputs(header, output) == EOF ||
        !print_tree_node(output, root, 0) ||
        ferror(output)) {
        return 0;
    }
    return 1;
}

int parse_tree_print(FILE *output, const SemanticNode *root) {
    return print_tree_report(output, "Parse tree:\n", root);
}

int semantic_tree_print(FILE *output, const SemanticNode *root) {
    return print_tree_report(output, "Annotated parse tree (semantic attributes):\n", root);
}

static SemanticType declared_type(const char *token_kind) {
    if (token_is(token_kind, "KW_BUO")) return TYPE_BUO;
    if (token_is(token_kind, "KW_NUMERO")) return TYPE_NUMERO;
    if (token_is(token_kind, "KW_SALITA")) return TYPE_SALITA;
    if (token_is(token_kind, "KW_LETRA")) return TYPE_LETRA;
    if (token_is(token_kind, "KW_KUNDISYON")) return TYPE_KUNDISYON;
    return TYPE_UNKNOWN;
}

static int is_numeric(SemanticType type) {
    return type == TYPE_BUO || type == TYPE_NUMERO;
}

static int is_expression_symbol(const char *symbol) {
    return strcmp(symbol, "expr") == 0 ||
           strcmp(symbol, "or_expr") == 0 ||
           strcmp(symbol, "and_expr") == 0 ||
           strcmp(symbol, "equality") == 0 ||
           strcmp(symbol, "relational") == 0 ||
           strcmp(symbol, "additive") == 0 ||
           strcmp(symbol, "term") == 0 ||
           strcmp(symbol, "unary") == 0 ||
           strcmp(symbol, "power") == 0 ||
           strcmp(symbol, "primary") == 0;
}

static void report_error(Analyzer *analyzer,
                         const SemanticNode *node,
                         const char *format,
                         ...) {
    va_list arguments;
    size_t line = node != NULL ? node->line : 0;
    size_t column = node != NULL ? node->column : 0;
    const char *lexeme = node != NULL ? node->lexeme : "";

    analyzer->error_count++;
    fprintf(stderr, "Semantic Error [Line %zu, Column %zu] near '%s': ",
            line, column, lexeme);
    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);
    fputc('\n', stderr);
}

static void report_warning(Analyzer *analyzer,
                           size_t line,
                           size_t column,
                           const char *lexeme,
                           const char *format,
                           ...) {
    va_list arguments;
    analyzer->warning_count++;
    fprintf(stderr, "Semantic Warning [Line %zu, Column %zu] near '%s': ",
            line, column, lexeme != NULL ? lexeme : "");
    va_start(arguments, format);
    vfprintf(stderr, format, arguments);
    va_end(arguments);
    fputc('\n', stderr);
}

static void report_internal_failure(Analyzer *analyzer, const char *message) {
    if (!analyzer->failed) {
        fprintf(stderr, "Semantic analysis failed: %s\n", message);
    }
    analyzer->failed = 1;
}

static SemanticSymbol *find_symbol(SemanticScope *scope, const char *name) {
    SemanticSymbol *symbol;
    for (; scope != NULL; scope = scope->parent) {
        for (symbol = scope->symbols; symbol != NULL; symbol = symbol->next) {
            if (strcmp(symbol->name, name) == 0) return symbol;
        }
    }
    return NULL;
}

static void record_symbol_snapshot(Analyzer *analyzer, const SemanticSymbol *symbol) {
    SymbolRecord *rec;
    if (analyzer->failed || symbol == NULL) return;
    rec = (SymbolRecord *)calloc(1, sizeof *rec);
    if (rec == NULL) {
        report_internal_failure(analyzer, "out of memory recording symbol table snapshot.");
        return;
    }
    copy_text(rec->name, sizeof rec->name, symbol->name);
    copy_text(rec->scope_label, sizeof rec->scope_label, symbol->scope_label);
    rec->type = symbol->type;
    rec->line = symbol->line;
    rec->column = symbol->column;
    rec->is_used = symbol->is_used;
    rec->initial_value = symbol->initial_value;
    rec->final_value = symbol->current_value;

    if (analyzer->records_tail == NULL) {
        analyzer->records_head = analyzer->records_tail = rec;
    } else {
        analyzer->records_tail->next = rec;
        analyzer->records_tail = rec;
    }
}

static SemanticSymbol *declare_symbol(Analyzer *analyzer,
                                      const SemanticNode *identifier,
                                      SemanticType type,
                                      ConstValue initial_val) {
    SemanticSymbol *symbol;

    if (identifier == NULL || analyzer->failed) return NULL;
    symbol = find_symbol(analyzer->scope, identifier->lexeme);
    if (symbol != NULL) {
        report_error(analyzer, identifier,
                     "identifier '%s' is already declared in the current or an enclosing scope; shadowing is not allowed.",
                     identifier->lexeme);
        return NULL;
    }

    symbol = (SemanticSymbol *)calloc(1, sizeof *symbol);
    if (symbol == NULL) {
        report_internal_failure(analyzer, "out of memory while adding a declaration.");
        return NULL;
    }
    copy_text(symbol->name, sizeof symbol->name, identifier->lexeme);
    copy_text(symbol->scope_label, sizeof symbol->scope_label, analyzer->scope->label);
    symbol->type = type;
    symbol->line = identifier->line;
    symbol->column = identifier->column;
    symbol->is_used = 0;
    symbol->initial_value = initial_val;
    symbol->current_value = initial_val;
    symbol->next = analyzer->scope->symbols;
    analyzer->scope->symbols = symbol;
    return symbol;
}

static int push_scope(Analyzer *analyzer, const char *prefix) {
    SemanticScope *scope;
    if (analyzer->failed) return 0;
    scope = (SemanticScope *)calloc(1, sizeof *scope);
    if (scope == NULL) {
        report_internal_failure(analyzer, "out of memory while entering a block scope.");
        return 0;
    }
    analyzer->scope_counter++;
    snprintf(scope->label, sizeof scope->label, "%s#%zu",
             prefix != NULL ? prefix : "block", analyzer->scope_counter);
    scope->parent = analyzer->scope;
    analyzer->scope = scope;
    return 1;
}

static void finalize_scope_symbols(Analyzer *analyzer, SemanticScope *scope) {
    SemanticSymbol *symbol = scope->symbols;
    while (symbol != NULL) {
        SemanticSymbol *next = symbol->next;
        if (!symbol->is_used) {
            report_warning(analyzer, symbol->line, symbol->column, symbol->name,
                           "Variable '%s' declared but not used.", symbol->name);
        }
        record_symbol_snapshot(analyzer, symbol);
        free(symbol);
        symbol = next;
    }
    scope->symbols = NULL;
}

static void pop_scope(Analyzer *analyzer) {
    SemanticScope *scope;
    if (analyzer->scope == NULL || analyzer->scope->parent == NULL) return;
    scope = analyzer->scope;
    analyzer->scope = scope->parent;
    finalize_scope_symbols(analyzer, scope);
    free(scope);
}

static SemanticType resolve_identifier(Analyzer *analyzer,
                                       const SemanticNode *identifier,
                                       ConstValue *out_val) {
    SemanticSymbol *symbol;
    if (out_val != NULL) out_val->state = VAL_RUNTIME;
    if (identifier == NULL) return TYPE_UNKNOWN;
    symbol = find_symbol(analyzer->scope, identifier->lexeme);
    if (symbol == NULL) {
        report_error(analyzer, identifier,
                     "identifier '%s' is used before it is declared or is outside its scope.",
                     identifier->lexeme);
        return TYPE_UNKNOWN;
    }
    symbol->is_used = 1;
    if (out_val != NULL) {
        if (analyzer->loop_depth > 0) {
            out_val->state = VAL_RUNTIME;
        } else {
            *out_val = symbol->current_value;
        }
    }
    return symbol->type;
}

static SemanticType terminal_type(Analyzer *analyzer,
                                  const SemanticNode *node,
                                  ConstValue *out_val) {
    if (out_val != NULL) out_val->state = VAL_RUNTIME;
    if (token_is(node->token_kind, "IDENTIFIER")) {
        return resolve_identifier(analyzer, node, out_val);
    }
    if (token_is(node->token_kind, "BUO_LITERAL")) {
        if (out_val != NULL) {
            out_val->state = VAL_BUO;
            out_val->buo_val = strtoll(node->lexeme, NULL, 10);
        }
        return TYPE_BUO;
    }
    if (token_is(node->token_kind, "NUMERO_LITERAL")) {
        if (out_val != NULL) {
            out_val->state = VAL_NUMERO;
            out_val->numero_val = strtod(node->lexeme, NULL);
        }
        return TYPE_NUMERO;
    }
    if (token_is(node->token_kind, "SALITA_LITERAL")) {
        if (out_val != NULL) {
            out_val->state = VAL_SALITA;
            copy_text(out_val->str_val, sizeof out_val->str_val, node->lexeme);
        }
        return TYPE_SALITA;
    }
    if (token_is(node->token_kind, "LETRA_LITERAL")) {
        if (out_val != NULL) {
            out_val->state = VAL_LETRA;
            copy_text(out_val->str_val, sizeof out_val->str_val, node->lexeme);
        }
        return TYPE_LETRA;
    }
    if (token_is(node->token_kind, "RES_TAMA")) {
        if (out_val != NULL) {
            out_val->state = VAL_KUNDISYON;
            out_val->bool_val = 1;
        }
        return TYPE_KUNDISYON;
    }
    if (token_is(node->token_kind, "RES_MALI")) {
        if (out_val != NULL) {
            out_val->state = VAL_KUNDISYON;
            out_val->bool_val = 0;
        }
        return TYPE_KUNDISYON;
    }
    if (token_is(node->token_kind, "KW_WALA")) {
        if (out_val != NULL) {
            out_val->state = VAL_WALA;
        }
        return TYPE_WALA;
    }
    return TYPE_UNKNOWN;
}

static void visit_node(Analyzer *analyzer, SemanticNode *node);

static SemanticType analyze_expression(Analyzer *analyzer,
                                       SemanticNode *node,
                                       ConstValue *out_val);
static SemanticNode *first_child_symbol(SemanticNode *node,
                                        const char *symbol);

static SemanticType store_type(SemanticNode *node, SemanticType type) {
    if (node != NULL) {
        node->has_semantic_type = 1;
        node->semantic_type = type;
    }
    return type;
}

static void check_type_match(Analyzer *analyzer,
                             const SemanticNode *location,
                             SemanticType expected,
                             SemanticType actual,
                             const char *context) {
    if (expected == TYPE_UNKNOWN || actual == TYPE_UNKNOWN) return;
    /* WALA is permitted in declarations and assignments as an uninitialized/voided value */
    if (actual == TYPE_WALA) return;
    if (expected != actual) {
        report_error(analyzer, location,
                     "%s requires type %s, but the expression has type %s (no implicit coercion).",
                     context, type_name(expected), type_name(actual));
    }
}

static SemanticType combine_binary(Analyzer *analyzer,
                                   const SemanticNode *operator,
                                   SemanticType left,
                                   ConstValue left_val,
                                   SemanticType right,
                                   ConstValue right_val,
                                   ConstValue *out_val) {
    const char *kind;
    int comparison;
    int equality;

    if (out_val != NULL) out_val->state = VAL_RUNTIME;
    if (left == TYPE_UNKNOWN || right == TYPE_UNKNOWN) return TYPE_UNKNOWN;

    kind = operator->token_kind;
    if (strncmp(kind, "TOKEN_", 6) == 0) kind += 6;

    equality = strcmp(kind, "REL_EQ") == 0 ||
               strcmp(kind, "REL_NEQ") == 0 ||
               strcmp(kind, "RES_KATUMBAS") == 0;

    /* WALA may only appear in ==, !=, and KATUMBAS */
    if (left == TYPE_WALA || right == TYPE_WALA) {
        if (equality) {
            if (out_val != NULL && left_val.state != VAL_RUNTIME && right_val.state != VAL_RUNTIME) {
                int both_wala = (left_val.state == VAL_WALA && right_val.state == VAL_WALA);
                out_val->state = VAL_KUNDISYON;
                out_val->bool_val = strcmp(kind, "REL_NEQ") == 0 ? !both_wala : both_wala;
            }
            return TYPE_KUNDISYON;
        }
        report_error(analyzer, operator,
                     "WALA cannot be used as an operand of '%s'; it is only allowed with ==, !=, or KATUMBAS.",
                     operator->lexeme);
        return TYPE_UNKNOWN;
    }

    if (strcmp(kind, "LOGIC_AND") == 0 || strcmp(kind, "LOGIC_OR") == 0) {
        if (left != TYPE_KUNDISYON || right != TYPE_KUNDISYON) {
            report_error(analyzer, operator,
                         "logical operators require KUNDISYON operands, not %s and %s.",
                         type_name(left), type_name(right));
            return TYPE_UNKNOWN;
        }
        if (out_val != NULL && left_val.state == VAL_KUNDISYON && right_val.state == VAL_KUNDISYON) {
            out_val->state = VAL_KUNDISYON;
            out_val->bool_val = strcmp(kind, "LOGIC_AND") == 0
                ? (left_val.bool_val && right_val.bool_val)
                : (left_val.bool_val || right_val.bool_val);
        }
        return TYPE_KUNDISYON;
    }

    comparison = equality ||
                 strcmp(kind, "REL_LT") == 0 ||
                 strcmp(kind, "REL_GT") == 0 ||
                 strcmp(kind, "REL_LTE") == 0 ||
                 strcmp(kind, "REL_GTE") == 0;
    if (comparison) {
        if (left != right) {
            report_error(analyzer, operator,
                         "comparison operands must have identical types (found %s and %s).",
                         type_name(left), type_name(right));
            return TYPE_UNKNOWN;
        }
        if (!equality && !is_numeric(left)) {
            report_error(analyzer, operator,
                         "relational operator '%s' requires numeric operands, not %s.",
                         operator->lexeme, type_name(left));
            return TYPE_UNKNOWN;
        }
        if (out_val != NULL && left_val.state != VAL_RUNTIME && right_val.state != VAL_RUNTIME &&
            left_val.state != VAL_UNINITIALIZED && right_val.state != VAL_UNINITIALIZED) {
            out_val->state = VAL_KUNDISYON;
            if (left == TYPE_BUO) {
                if (strcmp(kind, "REL_LT") == 0) out_val->bool_val = left_val.buo_val < right_val.buo_val;
                else if (strcmp(kind, "REL_GT") == 0) out_val->bool_val = left_val.buo_val > right_val.buo_val;
                else if (strcmp(kind, "REL_LTE") == 0) out_val->bool_val = left_val.buo_val <= right_val.buo_val;
                else if (strcmp(kind, "REL_GTE") == 0) out_val->bool_val = left_val.buo_val >= right_val.buo_val;
                else if (strcmp(kind, "REL_NEQ") == 0) out_val->bool_val = left_val.buo_val != right_val.buo_val;
                else out_val->bool_val = left_val.buo_val == right_val.buo_val;
            } else if (left == TYPE_NUMERO) {
                if (strcmp(kind, "REL_LT") == 0) out_val->bool_val = left_val.numero_val < right_val.numero_val;
                else if (strcmp(kind, "REL_GT") == 0) out_val->bool_val = left_val.numero_val > right_val.numero_val;
                else if (strcmp(kind, "REL_LTE") == 0) out_val->bool_val = left_val.numero_val <= right_val.numero_val;
                else if (strcmp(kind, "REL_GTE") == 0) out_val->bool_val = left_val.numero_val >= right_val.numero_val;
                else if (strcmp(kind, "REL_NEQ") == 0) out_val->bool_val = left_val.numero_val != right_val.numero_val;
                else out_val->bool_val = left_val.numero_val == right_val.numero_val;
            } else if (left == TYPE_KUNDISYON) {
                out_val->bool_val = strcmp(kind, "REL_NEQ") == 0
                    ? (left_val.bool_val != right_val.bool_val)
                    : (left_val.bool_val == right_val.bool_val);
            } else if (left == TYPE_SALITA || left == TYPE_LETRA) {
                int eq = strcmp(left_val.str_val, right_val.str_val) == 0;
                out_val->bool_val = strcmp(kind, "REL_NEQ") == 0 ? !eq : eq;
            }
        }
        return TYPE_KUNDISYON;
    }

    if (strcmp(kind, "OP_ADD") == 0 && left == TYPE_SALITA && right == TYPE_SALITA) {
        return TYPE_SALITA;
    }

    /* Strict static typing: no implicit BUO <-> NUMERO coercion */
    if (is_numeric(left) && is_numeric(right)) {
        if (left != right) {
            report_error(analyzer, operator,
                         "arithmetic operator '%s' requires matching operand types (found %s and %s; no implicit coercion).",
                         operator->lexeme, type_name(left), type_name(right));
            return TYPE_UNKNOWN;
        }
        /* '/' always yields NUMERO; '\' always yields BUO */
        if (strcmp(kind, "OP_DIV") == 0) {
            if (out_val != NULL && left_val.state != VAL_RUNTIME && right_val.state != VAL_RUNTIME &&
                left_val.state != VAL_UNINITIALIZED && right_val.state != VAL_UNINITIALIZED) {
                double denom = (left == TYPE_BUO) ? (double)right_val.buo_val : right_val.numero_val;
                double numer = (left == TYPE_BUO) ? (double)left_val.buo_val : left_val.numero_val;
                if (denom != 0.0) {
                    out_val->state = VAL_NUMERO;
                    out_val->numero_val = numer / denom;
                }
            }
            return TYPE_NUMERO;
        }
        if (strcmp(kind, "OP_INTDIV") == 0) {
            if (out_val != NULL && left_val.state != VAL_RUNTIME && right_val.state != VAL_RUNTIME &&
                left_val.state != VAL_UNINITIALIZED && right_val.state != VAL_UNINITIALIZED) {
                double denom = (left == TYPE_BUO) ? (double)right_val.buo_val : right_val.numero_val;
                double numer = (left == TYPE_BUO) ? (double)left_val.buo_val : left_val.numero_val;
                if (denom != 0.0) {
                    out_val->state = VAL_BUO;
                    out_val->buo_val = (long long)floor(numer / denom);
                }
            }
            return TYPE_BUO;
        }
        if (out_val != NULL && left_val.state == VAL_BUO && right_val.state == VAL_BUO) {
            out_val->state = VAL_BUO;
            if (strcmp(kind, "OP_ADD") == 0) out_val->buo_val = left_val.buo_val + right_val.buo_val;
            else if (strcmp(kind, "OP_SUB") == 0) out_val->buo_val = left_val.buo_val - right_val.buo_val;
            else if (strcmp(kind, "OP_MUL") == 0) out_val->buo_val = left_val.buo_val * right_val.buo_val;
            else if (strcmp(kind, "OP_MOD") == 0 && right_val.buo_val != 0)
                out_val->buo_val = left_val.buo_val % right_val.buo_val;
            else if (strcmp(kind, "OP_POW") == 0)
                out_val->buo_val = (long long)pow((double)left_val.buo_val, (double)right_val.buo_val);
            else out_val->state = VAL_RUNTIME;
        } else if (out_val != NULL && left_val.state == VAL_NUMERO && right_val.state == VAL_NUMERO) {
            out_val->state = VAL_NUMERO;
            if (strcmp(kind, "OP_ADD") == 0) out_val->numero_val = left_val.numero_val + right_val.numero_val;
            else if (strcmp(kind, "OP_SUB") == 0) out_val->numero_val = left_val.numero_val - right_val.numero_val;
            else if (strcmp(kind, "OP_MUL") == 0) out_val->numero_val = left_val.numero_val * right_val.numero_val;
            else if (strcmp(kind, "OP_MOD") == 0 && right_val.numero_val != 0.0)
                out_val->numero_val = fmod(left_val.numero_val, right_val.numero_val);
            else if (strcmp(kind, "OP_POW") == 0)
                out_val->numero_val = pow(left_val.numero_val, right_val.numero_val);
            else out_val->state = VAL_RUNTIME;
        }
        return left;
    }

    report_error(analyzer, operator,
                 "arithmetic operator requires compatible numeric operands%s.",
                 strcmp(kind, "OP_ADD") == 0 ? " or two SALITA operands" : "");
    return TYPE_UNKNOWN;
}

static const MethodSignature *find_method_signature(const char *object,
                                                    const char *method_token) {
    size_t i;
    for (i = 0; i < sizeof method_signatures / sizeof method_signatures[0]; ++i) {
        const MethodSignature *signature = &method_signatures[i];
        if (strcmp(signature->object, object) == 0 &&
            token_is(method_token, signature->method_token)) {
            return signature;
        }
    }
    return NULL;
}

static const char *parameter_type_name(ParameterType type) {
    switch (type) {
        case PARAM_SALITA: return "SALITA";
        case PARAM_NUMERIC: return "BUO or NUMERO";
        case PARAM_BUO: return "BUO";
        case PARAM_NUMERO: return "NUMERO";
        case PARAM_PRINTABLE: return "a printable type";
        default: return "a valid type";
    }
}

static int parameter_accepts(ParameterType expected, SemanticType actual) {
    if (actual == TYPE_UNKNOWN) return 1;
    switch (expected) {
        case PARAM_SALITA:
            return actual == TYPE_SALITA;
        case PARAM_NUMERIC:
            return is_numeric(actual);
        case PARAM_BUO:
            return actual == TYPE_BUO;
        case PARAM_NUMERO:
            return actual == TYPE_NUMERO;
        case PARAM_PRINTABLE:
            return actual != TYPE_NO_VALUE;
        default:
            return 0;
    }
}

static SemanticType analyze_call_production(Analyzer *analyzer,
                                            SemanticNode *node) {
    const char *object = strcmp(node->symbol, "ulam_call") == 0
        ? "ULAM" : "RESIBO";
    const MethodSignature *signature = NULL;
    SemanticNode *method_token = NULL;
    SemanticNode *arguments = first_child_symbol(node, "arg_list");
    size_t argument_count = 0;
    size_t argument_index = 0;
    size_t i;

    for (i = 0; i < node->child_count; ++i) {
        SemanticNode *child = node->children[i];
        if (child->is_terminal) {
            signature = find_method_signature(object, child->token_kind);
            if (signature != NULL) {
                method_token = child;
                break;
            }
        }
    }
    if (arguments != NULL) {
        for (i = 0; i < arguments->child_count; ++i) {
            SemanticNode *child = arguments->children[i];
            if (!child->is_terminal && strcmp(child->symbol, "expr") == 0) {
                argument_count++;
            }
        }
    }

    if (signature != NULL && signature->defined &&
        (argument_count < signature->minimum_arguments ||
         argument_count > signature->maximum_arguments)) {
        if (signature->minimum_arguments == signature->maximum_arguments) {
            report_error(analyzer, method_token,
                         "%s:%s expects %zu argument(s), but received %zu.",
                         object, signature->method_name,
                         signature->minimum_arguments, argument_count);
        } else {
            report_error(analyzer, method_token,
                         "%s:%s expects between %zu and %zu argument(s), but received %zu.",
                         object, signature->method_name,
                         signature->minimum_arguments,
                         signature->maximum_arguments, argument_count);
        }
    }

    if (arguments != NULL) {
        for (i = 0; i < arguments->child_count; ++i) {
            SemanticNode *argument = arguments->children[i];
            SemanticType actual;
            ParameterType expected;
            int has_expected = 0;

            if (argument->is_terminal || strcmp(argument->symbol, "expr") != 0) {
                continue;
            }
            actual = analyze_expression(analyzer, argument, NULL);
            if (signature != NULL && signature->defined) {
                if (argument_index < signature->parameter_count) {
                    expected = signature->parameters[argument_index];
                    has_expected = 1;
                } else if (signature->variadic) {
                    expected = signature->variadic_parameter;
                    has_expected = 1;
                }
                if (has_expected && actual != TYPE_UNKNOWN &&
                    !parameter_accepts(expected, actual)) {
                    report_error(analyzer, argument,
                                 "%s:%s argument %zu requires %s, but the expression has type %s.",
                                 object, signature->method_name, argument_index + 1,
                                 parameter_type_name(expected), type_name(actual));
                }
            }
            argument_index++;
        }
    }

    if (signature == NULL || !signature->defined) {
        return store_type(node, TYPE_UNKNOWN);
    }
    if (method_token != NULL) store_type(method_token, signature->result_type);
    return store_type(node, signature->result_type);
}

static SemanticType analyze_method_call(Analyzer *analyzer,
                                        SemanticNode *node,
                                        int expression_context) {
    SemanticNode *call = first_child_symbol(node, "ulam_call");
    SemanticType result;
    SemanticNode *method_token = NULL;
    size_t i;

    if (call == NULL) call = first_child_symbol(node, "resibo_call");
    if (call == NULL) return store_type(node, TYPE_UNKNOWN);
    result = analyze_call_production(analyzer, call);
    store_type(node, result);

    if (expression_context && result == TYPE_NO_VALUE) {
        for (i = 0; i < call->child_count; ++i) {
            SemanticNode *child = call->children[i];
            const MethodSignature *signature;
            const char *object = strcmp(call->symbol, "ulam_call") == 0
                ? "ULAM" : "RESIBO";
            if (!child->is_terminal) continue;
            signature = find_method_signature(object, child->token_kind);
            if (signature != NULL) {
                method_token = child;
                report_error(analyzer, method_token,
                             "%s:%s does not return a value and cannot be used in an expression.",
                             object, signature->method_name);
                break;
            }
        }
        return TYPE_UNKNOWN;
    }
    return result;
}

static SemanticType analyze_primary(Analyzer *analyzer,
                                    SemanticNode *node,
                                    ConstValue *out_val) {
    SemanticType result = TYPE_UNKNOWN;
    int found_value = 0;
    size_t i;

    if (out_val != NULL) out_val->state = VAL_RUNTIME;
    for (i = 0; i < node->child_count; ++i) {
        SemanticNode *child = node->children[i];
        if (child->is_terminal) {
            if (token_is(child->token_kind, "IDENTIFIER") ||
                token_is(child->token_kind, "BUO_LITERAL") ||
                token_is(child->token_kind, "NUMERO_LITERAL") ||
                token_is(child->token_kind, "SALITA_LITERAL") ||
                token_is(child->token_kind, "LETRA_LITERAL") ||
                token_is(child->token_kind, "RES_TAMA") ||
                token_is(child->token_kind, "RES_MALI") ||
                token_is(child->token_kind, "KW_WALA")) {
                result = terminal_type(analyzer, child, out_val);
                store_type(child, result);
                found_value = 1;
            }
        } else if (is_expression_symbol(child->symbol)) {
            result = analyze_expression(analyzer, child, out_val);
            found_value = 1;
        } else if (strcmp(child->symbol, "method_call") == 0) {
            result = analyze_method_call(analyzer, child, 1);
            if (out_val != NULL) out_val->state = VAL_RUNTIME;
            found_value = 1;
        }
    }
    return found_value ? result : TYPE_UNKNOWN;
}

static SemanticType analyze_unary(Analyzer *analyzer,
                                  SemanticNode *node,
                                  ConstValue *out_val) {
    const SemanticNode *prefix = NULL;
    SemanticNode *operand = NULL;
    SemanticType type;
    ConstValue inner_val;
    size_t i;

    inner_val.state = VAL_RUNTIME;
    if (out_val != NULL) out_val->state = VAL_RUNTIME;

    for (i = 0; i < node->child_count; ++i) {
        SemanticNode *child = node->children[i];
        if (child->is_terminal &&
            (token_is(child->token_kind, "LOGIC_NOT") ||
             token_is(child->token_kind, "OP_SUB"))) {
            prefix = child;
        } else if (!child->is_terminal && is_expression_symbol(child->symbol)) {
            operand = child;
        }
    }
    if (operand == NULL) return TYPE_UNKNOWN;
    type = analyze_expression(analyzer, operand, &inner_val);
    if (prefix == NULL || type == TYPE_UNKNOWN) {
        if (out_val != NULL) *out_val = inner_val;
        return type;
    }
    if (token_is(prefix->token_kind, "LOGIC_NOT")) {
        if (type != TYPE_KUNDISYON) {
            report_error(analyzer, prefix, "logical negation requires a KUNDISYON operand.");
            return TYPE_UNKNOWN;
        }
        if (out_val != NULL && inner_val.state == VAL_KUNDISYON) {
            out_val->state = VAL_KUNDISYON;
            out_val->bool_val = !inner_val.bool_val;
        }
        return TYPE_KUNDISYON;
    }
    if (!is_numeric(type)) {
        report_error(analyzer, prefix, "unary minus requires a numeric operand.");
        return TYPE_UNKNOWN;
    }
    if (out_val != NULL) {
        if (inner_val.state == VAL_BUO) {
            out_val->state = VAL_BUO;
            out_val->buo_val = -inner_val.buo_val;
        } else if (inner_val.state == VAL_NUMERO) {
            out_val->state = VAL_NUMERO;
            out_val->numero_val = -inner_val.numero_val;
        }
    }
    return type;
}

static SemanticType analyze_expression(Analyzer *analyzer,
                                       SemanticNode *node,
                                       ConstValue *out_val) {
    SemanticType result = TYPE_UNKNOWN;
    ConstValue acc_val;
    const SemanticNode *pending_operator = NULL;
    int found_value = 0;
    size_t i;

    acc_val.state = VAL_RUNTIME;
    if (out_val != NULL) out_val->state = VAL_RUNTIME;

    if (node == NULL) return TYPE_UNKNOWN;
    if (node->is_terminal) {
        return store_type(node, terminal_type(analyzer, node, out_val));
    }
    if (strcmp(node->symbol, "primary") == 0) {
        return store_type(node, analyze_primary(analyzer, node, out_val));
    }
    if (strcmp(node->symbol, "unary") == 0) {
        return store_type(node, analyze_unary(analyzer, node, out_val));
    }
    if (!is_expression_symbol(node->symbol)) return TYPE_UNKNOWN;

    for (i = 0; i < node->child_count; ++i) {
        SemanticNode *child = node->children[i];
        if (child->is_terminal) {
            if (token_is(child->token_kind, "LOGIC_AND") ||
                token_is(child->token_kind, "LOGIC_OR") ||
                token_is(child->token_kind, "REL_EQ") ||
                token_is(child->token_kind, "REL_NEQ") ||
                token_is(child->token_kind, "RES_KATUMBAS") ||
                token_is(child->token_kind, "REL_LT") ||
                token_is(child->token_kind, "REL_GT") ||
                token_is(child->token_kind, "REL_LTE") ||
                token_is(child->token_kind, "REL_GTE") ||
                token_is(child->token_kind, "OP_ADD") ||
                token_is(child->token_kind, "OP_SUB") ||
                token_is(child->token_kind, "OP_MUL") ||
                token_is(child->token_kind, "OP_DIV") ||
                token_is(child->token_kind, "OP_INTDIV") ||
                token_is(child->token_kind, "OP_MOD") ||
                token_is(child->token_kind, "OP_POW")) {
                pending_operator = child;
            }
        } else if (is_expression_symbol(child->symbol)) {
            ConstValue child_val;
            SemanticType child_type = analyze_expression(analyzer, child, &child_val);
            if (!found_value) {
                result = child_type;
                acc_val = child_val;
                found_value = 1;
            } else if (pending_operator != NULL) {
                ConstValue combined_val;
                result = combine_binary(analyzer, pending_operator,
                                        result, acc_val,
                                        child_type, child_val,
                                        &combined_val);
                acc_val = combined_val;
                pending_operator = NULL;
            }
        }
    }
    if (out_val != NULL) *out_val = acc_val;
    return store_type(node, found_value ? result : TYPE_UNKNOWN);
}

static SemanticNode *first_terminal(SemanticNode *node,
                                    const char *token_kind) {
    size_t i;
    for (i = 0; i < node->child_count; ++i) {
        SemanticNode *child = node->children[i];
        if (child->is_terminal && token_is(child->token_kind, token_kind)) {
            return child;
        }
    }
    return NULL;
}

static SemanticNode *first_child_symbol(SemanticNode *node,
                                        const char *symbol) {
    size_t i;
    for (i = 0; i < node->child_count; ++i) {
        SemanticNode *child = node->children[i];
        if (!child->is_terminal && strcmp(child->symbol, symbol) == 0) {
            return child;
        }
    }
    return NULL;
}

static void analyze_declarator(Analyzer *analyzer,
                               SemanticNode *node,
                               SemanticType type) {
    SemanticNode *identifier = first_terminal(node, "IDENTIFIER");
    SemanticNode *expression = first_child_symbol(node, "expr");
    ConstValue init_val;
    init_val.state = VAL_UNINITIALIZED;

    if (identifier == NULL) return;

    store_type(node, type);
    store_type(identifier, type);

    if (expression != NULL) {
        SemanticType initializer_type = analyze_expression(analyzer, expression, &init_val);
        check_type_match(analyzer, identifier, type, initializer_type,
                         "declaration initializer");
        if (initializer_type != TYPE_WALA && initializer_type != type) {
            init_val.state = VAL_RUNTIME;
        }
    }
    declare_symbol(analyzer, identifier, type, init_val);
}

static void analyze_declaration(Analyzer *analyzer,
                               SemanticNode *node) {
    SemanticType type = TYPE_UNKNOWN;
    size_t i;
    for (i = 0; i < node->child_count; ++i) {
        SemanticNode *child = node->children[i];
        if (child->is_terminal) {
            type = declared_type(child->token_kind);
            if (type != TYPE_UNKNOWN) break;
        }
    }
    if (type == TYPE_UNKNOWN) return;
    store_type(node, type);
    for (i = 0; i < node->child_count; ++i) {
        SemanticNode *child = node->children[i];
        if (!child->is_terminal && strcmp(child->symbol, "declarator") == 0) {
            analyze_declarator(analyzer, child, type);
        }
    }
}

static void analyze_assignment(Analyzer *analyzer,
                               SemanticNode *node) {
    SemanticNode *identifier = first_terminal(node, "IDENTIFIER");
    SemanticNode *expression = first_child_symbol(node, "expr");
    SemanticSymbol *symbol;
    SemanticType expression_type;
    ConstValue rhs_val;
    rhs_val.state = VAL_RUNTIME;

    if (identifier == NULL || expression == NULL) return;
    symbol = find_symbol(analyzer->scope, identifier->lexeme);
    if (symbol == NULL) {
        report_error(analyzer, identifier,
                     "identifier '%s' is used before it is declared or is outside its scope.",
                     identifier->lexeme);
    }
    if (symbol != NULL) {
        symbol->is_used = 1;
        store_type(identifier, symbol->type);
    }
    expression_type = analyze_expression(analyzer, expression, &rhs_val);
    if (symbol != NULL) {
        check_type_match(analyzer, identifier, symbol->type, expression_type,
                         "assignment");
        if (analyzer->loop_depth > 0) {
            symbol->current_value.state = VAL_RUNTIME;
        } else if (expression_type == TYPE_WALA || expression_type == symbol->type) {
            symbol->current_value = rhs_val;
        }
    }
}

static void analyze_input(Analyzer *analyzer, SemanticNode *node) {
    SemanticNode *identifier = first_terminal(node, "IDENTIFIER");
    SemanticSymbol *symbol = NULL;
    size_t i;

    if (identifier != NULL) {
        symbol = find_symbol(analyzer->scope, identifier->lexeme);
        if (symbol == NULL) {
            report_error(analyzer, identifier,
                         "input target '%s' is used before it is declared or is outside its scope.",
                         identifier->lexeme);
        } else {
            symbol->is_used = 1;
            symbol->current_value.state = VAL_RUNTIME;
            store_type(identifier, symbol->type);
        }
    }
    for (i = 0; i < node->child_count; ++i) {
        SemanticNode *child = node->children[i];
        if (!child->is_terminal && is_expression_symbol(child->symbol)) {
            SemanticType prompt_type = analyze_expression(analyzer, child, NULL);
            if (prompt_type != TYPE_UNKNOWN && prompt_type != TYPE_SALITA) {
                report_error(analyzer, child,
                             "BASA prompt expression must have type SALITA, not %s.",
                             type_name(prompt_type));
            }
        }
    }
}

static void analyze_condition(Analyzer *analyzer,
                              SemanticNode *expression,
                              const char *context) {
    SemanticType type = analyze_expression(analyzer, expression, NULL);
    if (type != TYPE_UNKNOWN && type != TYPE_KUNDISYON) {
        report_error(analyzer, expression,
                     "%s condition must have type KUNDISYON, not %s.",
                     context, type_name(type));
    }
}

static void analyze_block(Analyzer *analyzer, SemanticNode *node, const char *label) {
    size_t i;
    if (!push_scope(analyzer, label)) return;
    for (i = 0; i < node->child_count && !analyzer->failed; ++i) {
        visit_node(analyzer, node->children[i]);
    }
    pop_scope(analyzer);
}

static void analyze_if(Analyzer *analyzer, const SemanticNode *node) {
    size_t i;
    for (i = 0; i < node->child_count && !analyzer->failed; ++i) {
        SemanticNode *child = node->children[i];
        if (!child->is_terminal && strcmp(child->symbol, "expr") == 0) {
            analyze_condition(analyzer, child, "KUNG");
        } else if (!child->is_terminal) {
            visit_node(analyzer, child);
        }
    }
}

static void analyze_condition_loop(Analyzer *analyzer,
                                   SemanticNode *node,
                                   const char *label) {
    size_t i;
    analyzer->loop_depth++;
    for (i = 0; i < node->child_count && !analyzer->failed; ++i) {
        SemanticNode *child = node->children[i];
        if (!child->is_terminal && strcmp(child->symbol, "expr") == 0) {
            analyze_condition(analyzer, child, label);
        } else if (!child->is_terminal) {
            visit_node(analyzer, child);
        }
    }
    analyzer->loop_depth--;
}

static void analyze_para_loop(Analyzer *analyzer,
                              SemanticNode *node) {
    SemanticNode *identifier = first_terminal(node, "IDENTIFIER");
    SemanticNode *body = first_child_symbol(node, "block");
    SemanticType range_type = TYPE_UNKNOWN;
    ConstValue init_val;
    size_t expression_count = 0;
    size_t i;

    init_val.state = VAL_RUNTIME;

    for (i = 0; i < node->child_count && !analyzer->failed; ++i) {
        SemanticNode *child = node->children[i];
        if (!child->is_terminal && strcmp(child->symbol, "expr") == 0) {
            ConstValue expr_val;
            SemanticType type = analyze_expression(analyzer, child, &expr_val);
            if (type != TYPE_UNKNOWN && !is_numeric(type)) {
                report_error(analyzer, child,
                             "PARA range and step expressions must be numeric, not %s.",
                             type_name(type));
            }
            if (expression_count == 0) {
                range_type = type;
                init_val = expr_val;
            } else if (range_type != TYPE_UNKNOWN && type != TYPE_UNKNOWN && range_type != type) {
                report_error(analyzer, child,
                             "PARA loop bounds and step must have matching numeric types (found %s and %s).",
                             type_name(range_type), type_name(type));
            }
            expression_count++;
        }
    }

    if (!push_scope(analyzer, "para")) return;
    if (identifier != NULL) {
        SemanticSymbol *sym;
        store_type(identifier, range_type);
        sym = declare_symbol(analyzer, identifier, range_type, init_val);
        if (sym != NULL) {
            sym->is_used = 1;
            sym->current_value.state = VAL_RUNTIME;
        }
    }
    analyzer->loop_depth++;
    if (body != NULL) analyze_block(analyzer, body, "para_body");
    analyzer->loop_depth--;
    pop_scope(analyzer);
}

static void analyze_jump(Analyzer *analyzer, SemanticNode *node) {
    if (analyzer->loop_depth == 0) {
        SemanticNode *kw = first_terminal(node, "KW_HINTO");
        if (kw == NULL) kw = first_terminal(node, "KW_TULOY");
        report_error(analyzer, kw != NULL ? kw : node,
                     "'%s' is only valid inside a HABANG, ULIT, or PARA loop.",
                     kw != NULL ? kw->lexeme : node->lexeme);
    }
}

static void analyze_case_clause(Analyzer *analyzer,
                               SemanticNode *node,
                               SemanticType selector_type) {
    SemanticNode *body = first_child_symbol(node, "block");
    size_t i;

    for (i = 0; i < node->child_count; ++i) {
        SemanticNode *child = node->children[i];
        if (child->is_terminal &&
            (token_is(child->token_kind, "BUO_LITERAL") ||
             token_is(child->token_kind, "NUMERO_LITERAL") ||
             token_is(child->token_kind, "SALITA_LITERAL") ||
             token_is(child->token_kind, "LETRA_LITERAL") ||
             token_is(child->token_kind, "RES_TAMA") ||
             token_is(child->token_kind, "RES_MALI") ||
             token_is(child->token_kind, "KW_WALA"))) {
            SemanticType case_type = terminal_type(analyzer, child, NULL);
            store_type(child, case_type);
            if (selector_type != TYPE_UNKNOWN && case_type != TYPE_UNKNOWN &&
                case_type != TYPE_WALA && selector_type != case_type) {
                report_error(analyzer, child,
                             "KASO value of type %s does not match PILI selector type %s.",
                             type_name(case_type), type_name(selector_type));
            }
            break;
        }
    }

    if (body != NULL) analyze_block(analyzer, body, "kaso");
}

static void analyze_case(Analyzer *analyzer, SemanticNode *node) {
    SemanticType selector_type = TYPE_UNKNOWN;
    size_t i;

    for (i = 0; i < node->child_count && !analyzer->failed; ++i) {
        SemanticNode *child = node->children[i];
        if (!child->is_terminal && strcmp(child->symbol, "expr") == 0) {
            selector_type = analyze_expression(analyzer, child, NULL);
        } else if (!child->is_terminal && strcmp(child->symbol, "case_clause") == 0) {
            analyze_case_clause(analyzer, child, selector_type);
        } else if (!child->is_terminal && strcmp(child->symbol, "default_clause") == 0) {
            SemanticNode *body = first_child_symbol(child, "block");
            if (body != NULL) analyze_block(analyzer, body, "iba");
        } else if (!child->is_terminal) {
            visit_node(analyzer, child);
        }
    }
}

static void visit_node(Analyzer *analyzer, SemanticNode *node) {
    size_t i;
    if (node == NULL || analyzer->failed || node->is_terminal) return;

    if (is_expression_symbol(node->symbol)) {
        (void)analyze_expression(analyzer, node, NULL);
    } else if (strcmp(node->symbol, "declaration") == 0) {
        analyze_declaration(analyzer, node);
    } else if (strcmp(node->symbol, "assignment") == 0) {
        analyze_assignment(analyzer, node);
    } else if (strcmp(node->symbol, "input_stmt") == 0) {
        analyze_input(analyzer, node);
    } else if (strcmp(node->symbol, "method_call") == 0) {
        (void)analyze_method_call(analyzer, node, 0);
    } else if (strcmp(node->symbol, "block") == 0) {
        analyze_block(analyzer, node, "block");
    } else if (strcmp(node->symbol, "if_stmt") == 0) {
        analyze_if(analyzer, node);
    } else if (strcmp(node->symbol, "while_loop") == 0 ||
               strcmp(node->symbol, "habang_loop") == 0) {
        analyze_condition_loop(analyzer, node, "HABANG");
    } else if (strcmp(node->symbol, "repeat_loop") == 0) {
        analyze_condition_loop(analyzer, node, "ULIT/HABANG");
    } else if (strcmp(node->symbol, "para_loop") == 0) {
        analyze_para_loop(analyzer, node);
    } else if (strcmp(node->symbol, "jump_stmt") == 0) {
        analyze_jump(analyzer, node);
    } else if (strcmp(node->symbol, "case_stmt") == 0) {
        analyze_case(analyzer, node);
    } else {
        for (i = 0; i < node->child_count && !analyzer->failed; ++i) {
            visit_node(analyzer, node->children[i]);
        }
    }
}

static void write_semantic_symbol_table(const Analyzer *analyzer) {
    FILE *out = fopen(SEMANTIC_SYMBOL_TABLE_FILE, "w");
    const SymbolRecord *rec;
    char init_buf[64];
    char final_buf[64];

    if (out == NULL) return;

    fprintf(out, "JAVArice SEMANTIC SYMBOL TABLE\n");
    fprintf(out, "%-20s | %-10s | %-12s | %-6s | %-18s | %s\n",
            "IDENTIFIER", "TYPE", "SCOPE", "USED", "INITIAL VALUE", "FINAL VALUE");
    fprintf(out, "-------------------- | ---------- | ------------ | ------ | ------------------ | ------------------\n");

    for (rec = analyzer->records_head; rec != NULL; rec = rec->next) {
        format_const_value(&rec->initial_value, init_buf, sizeof init_buf);
        format_const_value(&rec->final_value, final_buf, sizeof final_buf);
        fprintf(out, "%-20s | %-10s | %-12s | %-6s | %-18s | %s\n",
                rec->name,
                type_name(rec->type),
                rec->scope_label,
                rec->is_used ? "YES" : "NO",
                init_buf,
                final_buf);
    }
    fclose(out);
    printf("Semantic symbol table written to '%s'.\n", SEMANTIC_SYMBOL_TABLE_FILE);
}

static void free_symbol_records(Analyzer *analyzer) {
    SymbolRecord *rec = analyzer->records_head;
    while (rec != NULL) {
        SymbolRecord *next = rec->next;
        free(rec);
        rec = next;
    }
    analyzer->records_head = analyzer->records_tail = NULL;
}

int semantic_analyze(SemanticNode *root, size_t *error_count) {
    Analyzer analyzer;
    SemanticScope global_scope;

    if (root == NULL || error_count == NULL) {
        fprintf(stderr, "Semantic analysis failed: missing syntax tree or result storage.\n");
        return 0;
    }
    memset(&analyzer, 0, sizeof analyzer);
    memset(&global_scope, 0, sizeof global_scope);
    copy_text(global_scope.label, sizeof global_scope.label, "global");
    analyzer.scope = &global_scope;

    visit_node(&analyzer, root);
    while (analyzer.scope != &global_scope) {
        pop_scope(&analyzer);
    }
    finalize_scope_symbols(&analyzer, &global_scope);
    write_semantic_symbol_table(&analyzer);
    free_symbol_records(&analyzer);

    *error_count = analyzer.error_count;
    return analyzer.failed ? 0 : 1;
}