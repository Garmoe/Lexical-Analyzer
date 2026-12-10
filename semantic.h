#ifndef JAVARICE_SEMANTIC_H
#define JAVARICE_SEMANTIC_H

#include <stddef.h>
#include <stdio.h>

typedef enum {
    TYPE_UNKNOWN,
    TYPE_NO_VALUE,
    TYPE_WALA,
    TYPE_BUO,
    TYPE_NUMERO,
    TYPE_SALITA,
    TYPE_LETRA,
    TYPE_KUNDISYON
} SemanticType;

typedef struct SemanticNode {
    char symbol[32];
    char token_kind[32];
    char lexeme[256];
    size_t line;
    size_t column;
    int is_terminal;
    int has_semantic_type;
    SemanticType semantic_type;
    struct SemanticNode *parent;
    struct SemanticNode **children;
    size_t child_count;
    size_t child_capacity;
} SemanticNode;

SemanticNode *semantic_node_create(const char *symbol);
SemanticNode *semantic_terminal_create(const char *token_kind,
                                       const char *lexeme,
                                       size_t line,
                                       size_t column);
int semantic_node_add_child(SemanticNode *parent, SemanticNode *child);
void semantic_tree_free(SemanticNode *node);
int semantic_analyze(SemanticNode *root, size_t *error_count);
int parse_tree_print(FILE *output, const SemanticNode *root);
int semantic_tree_print(FILE *output, const SemanticNode *root);

#endif