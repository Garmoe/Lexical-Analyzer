#include "../semantic.h"

#include <assert.h>
#include <stddef.h>

static SemanticNode *make_node(const char *symbol) {
    SemanticNode *node = semantic_node_create(symbol);
    assert(node != NULL);
    return node;
}

static void attach(SemanticNode *parent, SemanticNode *child) {
    assert(semantic_node_add_child(parent, child));
}

static SemanticNode *make_terminal(const char *kind, const char *lexeme) {
    SemanticNode *node = semantic_terminal_create(kind, lexeme, 1, 1);
    assert(node != NULL);
    return node;
}

static SemanticNode *make_expression(SemanticNode *parent) {
    static const char *const rules[] = {
        "expr", "or_expr", "and_expr", "equality", "relational",
        "additive", "term", "unary", "power", "primary"
    };
    SemanticNode *expression = make_node(rules[0]);
    SemanticNode *current = expression;
    size_t i;

    attach(parent, expression);
    for (i = 1; i < sizeof rules / sizeof rules[0]; ++i) {
        SemanticNode *next = make_node(rules[i]);
        attach(current, next);
        current = next;
    }
    return current;
}

int main(void) {
    SemanticNode *root = make_node("program");
    SemanticNode *data_section = make_node("data_section");
    SemanticNode *declaration = make_node("declaration");
    SemanticNode *declarator = make_node("declarator");
    SemanticNode *identifier = make_terminal("TOKEN_IDENTIFIER", "count");
    SemanticNode *expression;
    SemanticNode *condition_declaration = make_node("declaration");
    SemanticNode *condition_declarator = make_node("declarator");
    SemanticNode *condition_identifier = make_terminal("TOKEN_IDENTIFIER", "available");
    SemanticNode *condition_expression;
    SemanticNode *method_call = make_node("method_call");
    SemanticNode *ulam_call = make_node("ulam_call");
    SemanticNode *arguments = make_node("arg_list");
    SemanticNode *argument_expression;
    size_t error_count = 0;

    attach(root, data_section);
    attach(data_section, declaration);
    attach(declaration, make_terminal("TOKEN_KW_BUO", "BUO"));
    attach(declaration, declarator);
    attach(declarator, identifier);
    expression = make_expression(declarator);
    attach(expression, make_terminal("TOKEN_BUO_LITERAL", "1"));

    attach(data_section, condition_declaration);
    attach(condition_declaration, make_terminal("TOKEN_KW_KUNDISYON", "KUNDISYON"));
    attach(condition_declaration, condition_declarator);
    attach(condition_declarator, condition_identifier);
    condition_expression = make_expression(condition_declarator);
    attach(condition_expression, method_call);
    attach(method_call, ulam_call);
    attach(ulam_call, make_terminal("TOKEN_RES_ULAM", "ULAM"));
    attach(ulam_call, make_terminal("TOKEN_ACCESSOR", ":"));
    attach(ulam_call, make_terminal("TOKEN_RES_meron", "meron"));
    attach(ulam_call, make_terminal("TOKEN_LPAREN", "("));
    attach(ulam_call, arguments);
    argument_expression = make_expression(arguments);
    attach(argument_expression, make_terminal("TOKEN_SALITA_LITERAL", "\"Maya\""));
    attach(ulam_call, make_terminal("TOKEN_RPAREN", ")"));

    assert(semantic_analyze(root, &error_count));
    assert(error_count == 0);
    assert(declaration->has_semantic_type);
    assert(declaration->semantic_type == TYPE_BUO);
    assert(declarator->has_semantic_type);
    assert(declarator->semantic_type == TYPE_BUO);
    assert(identifier->has_semantic_type);
    assert(identifier->semantic_type == TYPE_BUO);
    assert(expression->has_semantic_type);
    assert(expression->semantic_type == TYPE_BUO);
    assert(condition_identifier->has_semantic_type);
    assert(condition_identifier->semantic_type == TYPE_KUNDISYON);
    assert(method_call->has_semantic_type);
    assert(method_call->semantic_type == TYPE_KUNDISYON);
    assert(ulam_call->has_semantic_type);
    assert(ulam_call->semantic_type == TYPE_KUNDISYON);

    semantic_tree_free(root);
    return 0;
}
