# JAVArice Lexer — Complete Technical Guide (`lexer.c`)

> **Scope:** Exhaustive reference for every section, constant, macro, data type, function, and scanning block in [`lexer.c`](file:///c:/A-UNIV/PPL/Lexical-Analyzer/lexer.c) (2,232 lines), followed by complete execution traces for the keyword **`BUO`** (including prefix/case edge cases) and [`guideline_tests/assignments.rice`](file:///c:/A-UNIV/PPL/Lexical-Analyzer/guideline_tests/assignments.rice).

---

## Table of Contents

1. [Architecture & Dual-Build Design](#1-architecture--dual-build-design)
2. [Headers, Constants, Macros & Globals](#2-headers-constants-macros--globals)
3. [Section 1: Token Definitions & Data Structures (Lines 11–108)](#3-section-1-token-definitions--data-structures-lines-11108)
4. [Section 2 & 3: Character Classes, Core DFA States & Declarations (Lines 110–188)](#4-section-2--3-character-classes-core-dfa-states--declarations-lines-110188)
5. [Section 4: DFA Implementation — States, Transitions, Table & Helpers (Lines 190–1578)](#5-section-4-dfa-implementation--states-transitions-table--helpers-lines-1901578)
6. [Section 5: Lexer Implementation — File Loading & Scanning Blocks (Lines 1580–2073)](#6-section-5-lexer-implementation--file-loading--scanning-blocks-lines-15802073)
7. [Section 6: Main Program & Output Report Assembly (Lines 2076–2232)](#7-section-6-main-program--output-report-assembly-lines-20762232)
8. [Deep-Dive Trace 1: How `BUO` Is Handled](#8-deep-dive-trace-1-how-buo-is-handled)
9. [Deep-Dive Trace 2: Complete Trace of `guideline_tests/assignments.rice`](#9-deep-dive-trace-2-complete-trace-of-guideline_testsassignmentsrice)

---

## 1. Architecture & Dual-Build Design

`lexer.c` implements a **Deterministic Finite Automaton (DFA)** lexical analyzer for the **JAVArice** programming language. It is self-contained in a single C11 translation unit and supports two build modes:

| Build Mode | How Compiled | Behavior |
| :--- | :--- | :--- |
| **Standalone Lexer (`lexer.exe`)** | `gcc -std=c11 -Wall -Wextra -pedantic lexer.c -o lexer.exe` | Compiles all 6 sections including `copy_stream()` and `main()`. Reads a `.rice` file and produces `Symbol Table`. |
| **Embedded Parser Library** | [`parser.c`](file:///c:/A-UNIV/PPL/Lexical-Analyzer/parser.c#L14-L15) defines `#define PARSER_BUILD` then `#include "lexer.c"` | Suppresses Section 6 (`#ifndef PARSER_BUILD`), exposing `Token`, `TokenKind`, `dfa_token_kind_name()`, etc., directly to the parser without needing a separate `.h` file. |

### Processing Pipeline

```text
  <source.rice>
        │
        ▼
  lexer_read_source()  ──[invalid extension / non-regular file / bad byte]──► Write raw error to "Symbol Table" & exit(1)
        │ (heap-allocated buffer `source`, byte length `source_length`)
        ▼
  lexer_scan()
        ├──► token_table (tmpfile)   : Formatted rows: "<TOKEN_NAME> | <lexeme>"
        ├──► scan_log    (tmpfile)   : Character SCAN, DFA qX --[c]--> qY, PASS / ACCEPT / REJECT lines
        └──► token_list  (TokenList) : Structured in-memory array of (TokenKind, lexeme, line, column) + TOKEN_EOF
        │
        ▼
  main() assembles "Symbol Table"
        ├── 1. Header + copied `token_table`
        ├── 2. DFA legend + copied `scan_log`
        └── 3. PARSER_TOKEN_STREAM_BEGIN ... (KIND|line|col|HEX_LEXEME) ... PARSER_TOKEN_STREAM_END
```

### File Section Map

| Section | Lines | Purpose |
| :--- | :---: | :--- |
| **Preamble** | `1–9` | Standard headers and `#define` constants |
| **1. Token Definitions** | `11–108` | `TokenKind` enum (72 kinds), `Token`, `TokenList`, `AcceptingState` |
| **2. DFA Declarations** | `110–181` | Character classes, core state IDs, inline char helpers, DFA prototypes |
| **3. Lexer Declarations** | `183–188` | Public `lexer_read_source()` and `lexer_scan()` prototypes |
| **4. DFA Implementation** | `190–1578` | Trie word states (`q1`–`q203`), symbol states (`q920`–`q945`), `accepting_states[]`, step functions, token list helpers, report writers |
| **5. Lexer Implementation** | `1580–2073` | Trace writers, buffer growth, source validator/reader, 8-branch `lexer_scan()` loop |
| **6. Main Program** | `2076–2232` | `#ifndef PARSER_BUILD` guard, `copy_stream()`, CLI `main()` orchestrating output |

---

## 2. Headers, Constants, Macros & Globals

### Standard Library Headers (`lexer.c:1-6`)

| Header | Used For |
| :--- | :--- |
| `<stdio.h>` | `FILE`, `fopen`, `fgetc`, `ungetc`, `tmpfile`, `fprintf`, `snprintf`, `fputs`, `fputc`, `fread`, `fwrite`, `fseek`, `ferror`, `fclose` |
| `<stdlib.h>` | `malloc`, `realloc`, `free`, `EXIT_SUCCESS`, `EXIT_FAILURE` |
| `<string.h>` | `strlen`, `memcpy`, `strncpy`, `strerror` |
| `<ctype.h>` | `isalpha`, `isdigit` (always cast with `(unsigned char)` to avoid UB on negative `char`) |
| `<errno.h>` | `errno` for diagnostic OS error messages when file operations or `tmpfile()` fail |
| `<sys/stat.h>` | `struct stat`, `stat()`, and `S_ISREG()` to ensure the input path is an existing regular file (not a directory/device) |

### Constants, Static State & Macros

- **`SYMBOL_TABLE_FILE`** (`lexer.c:8`): `"Symbol Table"` — hard-coded output report filename created in the current working directory.
- **`EXTENSION_ERROR_MESSAGE`** (`lexer.c:9`): `"Input must use the .rice file extension."` — emitted on stderr and written to `Symbol Table` when `valid_source_extension()` returns `0`.
- **`read_error_message[256]`** (`lexer.c:1636`): Static buffer storing the last input-loading error so `main()` can mirror the exact error message into `Symbol Table` when `lexer_read_source()` fails.
- **`READ_FAIL(...)`** (`lexer.c:1638-1642`):
  ```c
  #define READ_FAIL(...) \
      do { \
          snprintf(read_error_message, sizeof read_error_message, __VA_ARGS__); \
          fprintf(stderr, "%s\n", read_error_message); \
      } while (0)
  ```
  Formats the error into `read_error_message` and prints it to `stderr`. Uses `do { ... } while (0)` so the macro expands safely as a single statement inside unbraced `if`/`else` blocks.

---

## 3. Section 1: Token Definitions & Data Structures (Lines 11–108)

### 3.1 `TokenKind` Enum (`lexer.c:15-88`) — 72 Enumerators

| Category | Enumerators | Count |
| :--- | :--- | :---: |
| **Keywords** | `TOKEN_KIND_KW_BASA`, `KW_BUO`, `KW_HABANG`, `KW_HAKBANG`, `KW_HANGGANG`, `KW_HINTO`, `KW_IBA`, `KW_KASO`, `KW_KUNDI`, `KW_KUNDISYON`, `KW_KUNG`, `KW_LETRA`, `KW_NUMERO`, `KW_PARA`, `KW_PILI`, `KW_SALITA`, `KW_TULOY`, `KW_ULIT`, `KW_WALA` | 19 |
| **Reserved Words** | `TOKEN_KIND_RES_KATUMBAS`, `TOKEN_KIND_RES_MALI`, `TOKEN_KIND_RES_TAMA` | 3 |
| **Built-in Objects** | `TOKEN_KIND_RES_RESIBO`, `TOKEN_KIND_RES_ULAM` | 2 |
| **Built-in Methods** | `TOKEN_KIND_RES_BAWAS`, `RES_BAYARAN`, `RES_DAGDAG`, `RES_DISKWENTO`, `RES_HATIAN`, `RES_ILAGAY`, `RES_ILIMBAG`, `RES_KALKULA`, `RES_KUMUHA`, `RES_LINISIN`, `RES_MERON` | 11 |
| **Transaction Verbs** | `TOKEN_KIND_RES_BAYAD`, `TOKEN_KIND_RES_HAIN`, `TOKEN_KIND_RES_LUTO`, `TOKEN_KIND_RES_ORDER` | 4 |
| **Noise Words** | `TOKEN_KIND_NOISE_WORD` (shared by all 11 ignored Filipino filler words) | 1 |
| **Identifiers** | `TOKEN_KIND_IDENTIFIER` | 1 |
| **Literals** | `TOKEN_KIND_BUO_LITERAL` (int), `TOKEN_KIND_NUMERO_LITERAL` (decimal), `TOKEN_KIND_LETRA_LITERAL` (char), `TOKEN_KIND_SALITA_LITERAL` (string) | 4 |
| **Arithmetic Ops** | `TOKEN_KIND_OP_ADD` (`+`), `OP_SUB` (`-`), `OP_MUL` (`*`), `OP_DIV` (`/`), `OP_MOD` (`%`), `OP_POW` (`^`), `OP_INTDIV` (`\`) | 7 |
| **Relational Ops** | `TOKEN_KIND_REL_EQ` (`==`), `REL_NEQ` (`!=`), `REL_GT` (`>`), `REL_GTE` (`>=`), `REL_LT` (`<`), `REL_LTE` (`<=`) | 6 |
| **Logical Ops** | `TOKEN_KIND_LOGIC_AND` (`&&`), `LOGIC_OR` (`\|\|`), `LOGIC_NOT` (`!`) | 3 |
| **Other Operators** | `TOKEN_KIND_ACCESSOR` (`:`), `TOKEN_KIND_ASSIGNMENT` (`=`) | 2 |
| **Delimiters** | `TOKEN_KIND_LPAREN` (`(`), `RPAREN` (`)`), `LBRACE` (`{`), `RBRACE` (`}`) | 4 |
| **Punctuation** | `TOKEN_KIND_SEPARATOR` (`,`), `TOKEN_KIND_TERMINATOR` (`.`) | 2 |
| **Special / Stream** | `TOKEN_KIND_INVALID`, `TOKEN_KIND_LINE_COMMENT`, `TOKEN_KIND_EOF` | 3 |

### 3.2 Structs (`lexer.c:90-107`)

1. **`Token` (`lexer.c:90-95`)**
   ```c
   typedef struct {
       TokenKind kind;
       char lexeme[256];
       size_t line;
       size_t column;
   } Token;
   ```
   Stores a recognized token (or `TOKEN_KIND_INVALID` / `TOKEN_KIND_LINE_COMMENT` / `TOKEN_KIND_EOF`) for the in-memory stream. `lexeme` is a fixed 256-byte buffer (truncated at 255 characters via `strncpy` or `memcpy` for long comments/lexemes). `line` and `column` are 1-based starting coordinates.

2. **`TokenList` (`lexer.c:97-101`)**
   ```c
   typedef struct {
       Token *items;
       size_t count;
       size_t capacity;
   } TokenList;
   ```
   Dynamic array of `Token` records. Starts empty (`NULL`, `0`, `0`) and doubles capacity starting at `64` on demand.

3. **`AcceptingState` (`lexer.c:103-107`)**
   ```c
   typedef struct {
       int state;
       TokenKind kind;
       char classification[32];
   } AcceptingState;
   ```
   Associates a DFA accepting state number (`state`) with its `TokenKind` and human-readable trace classification string (e.g., `"KEYWORD"`, `"IDENTIFIER"`, `"OPERATOR"`).

---

## 4. Section 2 & 3: Character Classes, Core DFA States & Declarations (Lines 110–188)

### 4.1 Character Class Enum (`lexer.c:114-120`)

| Constant | Value | Meaning |
| :--- | :---: | :--- |
| `CLASS_ALPHA` | `256` | ASCII alphabetic (`A`–`Z`, `a`–`z` via `isalpha`) |
| `CLASS_DIGIT` | `257` | ASCII decimal digit (`0`–`9` via `isdigit`) |
| `CLASS_UNDERSCORE` | `258` | `'_'` |
| `CLASS_WHITESPACE` | `259` | `' '`, `'\t'`, `'\r'`, `'\n'` |
| `CLASS_SYMBOL` | `261` | Everything else (operators, punctuation, quotes, `@`, unrecognized ASCII symbols) |

> **Why values start at `256`:** Any `unsigned char` is in `0..255`, so starting class IDs at `256` prevents collisions with raw byte values. (Note: `260` is unused.)

### 4.2 Core & Literal DFA States (`lexer.c:125-137`)

| State Constant | Numeric ID | Trace Name | Accepting? | Role |
| :--- | :---: | :--- | :---: | :--- |
| `STATE_START` | `0` | `q0` | No | Initial DFA state before any character of a token is consumed (also self-loop target for whitespace). |
| `STATE_IDENTIFIER` | `900` | `q900` | **Yes** | General identifier state (`TOKEN_KIND_IDENTIFIER`). Reached directly for non-trie letters or when a trie prefix diverges. |
| `STATE_INTEGER` | `901` | `q901` | **Yes** | One or more digits (`TOKEN_KIND_BUO_LITERAL`). |
| `STATE_DECIMAL` | `902` | `q902` | **Yes** | Digits + `.` + digits (`TOKEN_KIND_NUMERO_LITERAL`). |
| `STATE_STRING` | `903` | `q903` | No | Inside `"..."` string literal; loops until closing `"` or newline/EOF. |
| `STATE_COMMENT` | `904` | `q904` | No* | Inside `@...` line comment; loops until `\n` or `\r`. (*Not in `accepting_states[]`; accepted directly by Block 2). |
| `STATE_ERROR` | `905` | `q905` | No | Sink/diagnostic state logged on unrecognized symbols, leading underscores, or invalid char literals. |
| `STATE_CHAR` | `906` | `q906` | No | After opening `'` of a character literal. |
| `STATE_STRING_END` | `907` | `q907` | **Yes** | After closing `"` (`TOKEN_KIND_SALITA_LITERAL`). |
| `STATE_CHAR_END` | `908` | `q908` | **Yes** | After closing `'` (`TOKEN_KIND_LETRA_LITERAL`). |
| `STATE_CHAR_READ` | `909` | `q909` | No | After consuming the single character inside `'x'`; expects closing `'`. |

### 4.3 Character & Inline Helper Functions (`lexer.c:141-170`)

- **`is_identifier_start(int character)` (`lexer.c:141-143`):** `static` inline-style check returning `1` iff `dfa_char_class(character) == CLASS_ALPHA`. (ASCII only; `ñ`/`Ñ` is handled separately by `dfa_is_identifier_start`).
- **`is_identifier_part(int character)` (`lexer.c:145-148`):** `static` check returning `1` iff `character` is `CLASS_ALPHA`, `CLASS_DIGIT`, or `CLASS_UNDERSCORE`.
- **`dfa_char_class(int c)` (`lexer.c:154-160`):** Maps a single byte `c` to one of the five `CLASS_*` values in priority order: `isalpha` -> `isdigit` -> `'_'` -> `dfa_is_whitespace` -> `CLASS_SYMBOL`.
- **`dfa_char_class_label(int c)` (`lexer.c:162-170`):** Returns the human-readable trace string `"LETTER"`, `"DIGIT"`, `"UNDERSCORE"`, `"WHITESPACE"`, or `"SYMBOL"`.

### 4.4 Section 3 Public Lexer API (`lexer.c:187-188`)

- `int lexer_read_source(const char *path, char **source, size_t *length);`
- `int lexer_scan(const char *source, size_t length, FILE *log, FILE *tokens, TokenList *collector);`

---

## 5. Section 4: DFA Implementation — States, Transitions, Table & Helpers (Lines 190–1578)

### 5.1 Word Trie States (`WORD_L = 1` .. `WORD_BASA = 203`, `lexer.c:194-242`)

All **50** reserved words, keywords, built-in objects/methods, transaction verbs, and noise words are compiled directly into a **prefix tree (trie)** of enum states `q1` through `q203`.

- **Shared prefixes minimize state count:**
  - `B` (`q12`) splits to `BU` (`q13` -> `BUO` `q14`) and `BA` (`q147` -> `BAY` -> `BAYA` -> `BAYAD` `q150`, or `BAS` -> `BASA` `q203`).
  - `L` (`q1`) splits to `LE` (`q2` -> `LETRA` `q5`) and `LU` (`q141` -> `LUTO` `q143`).
  - `H` (`q35`) splits to `HI` (`q36` -> `HINTO` `q39`) and `HA` (`q144` -> `HAIN` `q146`, `HABANG` `q178`, `HANGGANG` `q184`, `HAKBANG` `q189`).
  - `K` (`q21`) splits into `KU` (`KUN` -> `KUNG` `q30` or `KUND` -> `KUNDI` `q25` -> `KUNDISYON` `q29`) and `KA` (`q56` -> `KASO` `q201` or `KATUMBAS` `q62`).
  - `U` (`q31`) splits at `UL` (`q32`) into `ULIT` (`q34`) and `ULAM` (`q64`).
  - Lowercase built-ins & noise words share lowercase roots: `il` (`ilagay`/`ilimbag`), `k` (`kumuha`/`kalkula`), `d` (`dagdag`/`diskwento`), `b` (`bawas`/`bayaran`), `l` (`linisin`/`lang`), `n` (`na`/`nang`/`ng`/`ngani`/`nito`), `a` (`at`/`ang`/`ay`).
- **Strictly case-sensitive:** Uppercase `B` enters `WORD_B (q12)`, whereas lowercase `b` enters `WORD_b (q94)`. Note also that intermediate prefixes that are themselves valid words (like `KUNDI` inside `KUNDISYON`, `na` inside `nang`, or `ng` inside `ngani`) are valid accepting states along the path.

### 5.2 Symbol States (`SYMBOL_DOT = 920` .. `SYMBOL_PIPE_PIPE = 945`, `lexer.c:243-254`)

| State | ID | Lexeme | Accepting? | TokenKind |
| :--- | :---: | :--- | :---: | :--- |
| `SYMBOL_DOT` | `q920` | `.` | Yes | `TOKEN_KIND_TERMINATOR` |
| `SYMBOL_COMMA` | `q921` | `,` | Yes | `TOKEN_KIND_SEPARATOR` |
| `SYMBOL_COLON` | `q922` | `:` | Yes | `TOKEN_KIND_ACCESSOR` |
| `SYMBOL_LEFT_PAREN` | `q923` | `(` | Yes | `TOKEN_KIND_LPAREN` |
| `SYMBOL_RIGHT_PAREN` | `q924` | `)` | Yes | `TOKEN_KIND_RPAREN` |
| `SYMBOL_LEFT_BRACE` | `q925` | `{` | Yes | `TOKEN_KIND_LBRACE` |
| `SYMBOL_RIGHT_BRACE` | `q926` | `}` | Yes | `TOKEN_KIND_RBRACE` |
| `SYMBOL_PLUS` | `q927` | `+` | Yes | `TOKEN_KIND_OP_ADD` |
| `SYMBOL_MINUS` | `q928` | `-` | Yes | `TOKEN_KIND_OP_SUB` |
| `SYMBOL_STAR` | `q929` | `*` | Yes | `TOKEN_KIND_OP_MUL` |
| `SYMBOL_SLASH` | `q930` | `/` | Yes | `TOKEN_KIND_OP_DIV` |
| `SYMBOL_PERCENT` | `q931` | `%` | Yes | `TOKEN_KIND_OP_MOD` |
| `SYMBOL_BACKSLASH` | `q932` | `\` | Yes | `TOKEN_KIND_OP_INTDIV` |
| `SYMBOL_CARET` | `q933` | `^` | Yes | `TOKEN_KIND_OP_POW` |
| `SYMBOL_EQUAL` | `q934` | `=` | Yes | `TOKEN_KIND_ASSIGNMENT` |
| `SYMBOL_EQUAL_EQUAL` | `q935` | `==` | Yes | `TOKEN_KIND_REL_EQ` |
| `SYMBOL_BANG` | `q936` | `!` | Yes | `TOKEN_KIND_LOGIC_NOT` |
| `SYMBOL_BANG_EQUAL` | `q937` | `!=` | Yes | `TOKEN_KIND_REL_NEQ` |
| `SYMBOL_GREATER` | `q938` | `>` | Yes | `TOKEN_KIND_REL_GT` |
| `SYMBOL_GREATER_EQUAL` | `q939` | `>=` | Yes | `TOKEN_KIND_REL_GTE` |
| `SYMBOL_LESS` | `q940` | `<` | Yes | `TOKEN_KIND_REL_LT` |
| `SYMBOL_LESS_EQUAL` | `q941` | `<=` | Yes | `TOKEN_KIND_REL_LTE` |
| `SYMBOL_AMPERSAND` | `q942` | `&` | **No** | *(Intermediate only; lone `&` triggers `REJECT`)* |
| `SYMBOL_AMPERSAND_AMPERSAND` | `q943` | `&&` | Yes | `TOKEN_KIND_LOGIC_AND` |
| `SYMBOL_PIPE` | `q944` | `\|` | **No** | *(Intermediate only; lone `\|` triggers `REJECT`)* |
| `SYMBOL_PIPE_PIPE` | `q945` | `\|\|` | Yes | `TOKEN_KIND_LOGIC_OR` |

### 5.3 `accepting_states[]` Table (`lexer.c:256-336`)

A static array of **79** `AcceptingState` entries:
- **50 word entries** (`257–306`): 19 `"KEYWORD"`, 3 `"RESERVED_WORD"`, 2 `"BUILT_IN_OBJECT"`, 11 `"BUILT_IN_METHOD"`, 4 `"TRANSACTION_VERB"`, 11 `"IGNORED_NOISE_WORD"`.
- **24 symbol entries** (`307–330`): `"PUNCTUATION"`, `"OPERATOR"`, `"DELIMITER"`, `"ARITHMETIC_OPERATOR"`, `"RELATIONAL_OPERATOR"`, `"LOGICAL_OPERATOR"`.
- **5 general/literal entries** (`331–335`): `STATE_IDENTIFIER`, `STATE_INTEGER`, `STATE_DECIMAL`, `STATE_STRING_END`, `STATE_CHAR_END`.

### 5.4 Every Function in Section 4

| Function | Lines | Detailed Behavior |
| :--- | :---: | :--- |
| `dfa_is_filipino_letter(source, position, length)` | `338–341` | Checks `position + 1 < length` and UTF-8 byte pair `0xC3 0xB1` (`ñ`) or `0xC3 0x91` (`Ñ`). Returns `1` if matched, `0` otherwise. |
| `dfa_is_identifier_start(source, position, length)` | `343–346` | Returns `1` if byte(s) at `position` are `ñ`/`Ñ` OR `is_identifier_start(source[position])` (`CLASS_ALPHA`). |
| `dfa_is_identifier_part(source, position, length)` | `348–351` | Returns `1` if byte(s) at `position` are `ñ`/`Ñ` OR `is_identifier_part(source[position])` (letter, digit, or `_`). |
| `dfa_is_whitespace(character)` | `353–356` | Returns `1` for `' '`, `'\t'`, `'\r'`, or `'\n'`. |
| `dfa_find_accept(state)` | `358–366` | Linearly scans `accepting_states[]` (79 items). Returns `&accepting_states[i]` on match, or `NULL` if `state` is non-accepting (e.g., partial word prefix `WORD_BU`, `q942`, `q944`). |
| `dfa_step_word(state, character)` | `368–1269` | `static` transition table for `WORD_L`..`WORD_BASA` (`q1`–`q203`). Each case switches on the next expected character of a trie branch. On `default`: returns `STATE_IDENTIFIER (q900)` if `is_identifier_part(character)`, or `-1` if the character is a non-identifier boundary. |
| `dfa_step_symbol(state, character)` | `1271–1294` | `static` 2-character operator upgrade table for `SYMBOL_DOT`..`SYMBOL_PIPE_PIPE`. Upgrades `=`->`==`, `!`->`!=`, `>`->`>=`, `<`->`<=`, `&`->`&&`, `\|`->`\|\|`; returns `-1` for all other states/characters. |
| `dfa_step(state, character)` | `1296–1387` | Master DFA transition function:<br>1. `1..203` (`WORD_L..WORD_BASA`) -> `dfa_step_word()`<br>2. `920..945` (`SYMBOL_DOT..SYMBOL_PIPE_PIPE`) -> `dfa_step_symbol()`<br>3. `STATE_START (0)` -> checks 25 word-starter chars, 20 single symbols, `"` (`STATE_STRING`), `'` (`STATE_CHAR`), `@` (`STATE_COMMENT`), then falls back to `dfa_char_class`: `CLASS_ALPHA`->`q900`, `CLASS_DIGIT`->`q901`, `CLASS_WHITESPACE`->`q0`, else `STATE_ERROR (q905)`.<br>4. `STATE_IDENTIFIER (900)` -> self-loop on `is_identifier_part`, else `-1`.<br>5. `STATE_INTEGER (901)` -> `CLASS_DIGIT`->`q901`, `'.'`->`q902`, else `-1`.<br>6. `STATE_DECIMAL (902)` -> `CLASS_DIGIT`->`q902`, else `-1`.<br>7. `STATE_STRING (903)` -> `\n`/`\r`->`-1`, `"`->`STATE_STRING_END (q907)`, else `q903`.<br>8. `STATE_CHAR (906)` -> `'`, `\n`, `\r` -> `STATE_ERROR (q905)`, else `STATE_CHAR_READ (q909)`.<br>9. `STATE_CHAR_READ (909)` -> `'`->`STATE_CHAR_END (q908)`, else `STATE_ERROR (q905)`.<br>10. `STATE_STRING_END` / `STATE_CHAR_END` -> `-1`.<br>11. `STATE_COMMENT (904)` -> `\n`/`\r`->`-1`, else `q904`. |
| `dfa_token_kind_name(kind)` | `1389–1465` | Maps `TokenKind` to printable string names. Notable naming quirks: built-in methods return lowercase suffixes (`TOKEN_RES_bawas`, `TOKEN_RES_dagdag`, etc., matching JAVArice's lowercase method names), `TOKEN_KIND_INVALID` returns `"INVALID"`, and `TOKEN_KIND_LINE_COMMENT` returns `"LINE_COMMENT"`. |
| `dfa_write_symbol_span(out, type, lexeme, length)` | `1467–1493` | Writes a formatted `Symbol Table` row: `%-24s \| ` followed by `lexeme` padded with spaces to 40 display columns. Handles UTF-8 `ñ`/`Ñ` as 2 output bytes with `displayed_width` incremented by `1` (preserving column alignment), and escapes literal `\|` as `\\\|` (width +2). |
| `token_list_init(list)` | `1495–1500` | Zero-initializes a `TokenList` (`items = NULL`, `count = 0`, `capacity = 0`). |
| `token_list_append(list, kind, lexeme, line, column)` | `1502–1522` | Appends a `Token`, doubling capacity from `64` via `realloc` when full. Safely truncates `lexeme` to 255 bytes + NUL. Returns `0` on allocation failure or `NULL` list. |
| `token_list_free(list)` | `1524–1531` | Frees `list->items` and resets pointers/counters. |
| `emit_token_record(collector, kind, lexeme, line, column)` | `1533–1536` | Wrapper around `token_list_append`; returns `1` immediately if `collector == NULL` (allowing callers to scan without collecting). |
| `record_token(collector, errors, kind, lexeme, line, column)` | `1538–1545` | Calls `emit_token_record()`; on failure prints an out-of-memory diagnostic to `stderr` and increments `*errors`. |
| `dfa_write_symbol(out, kind, lexeme)` | `1547–1549` | Convenience wrapper calling `dfa_write_symbol_span(out, dfa_token_kind_name(kind), lexeme, strlen(lexeme))`. |
| `dfa_write_acceptance_span(out, lexeme, length, kind, classification, state)` | `1551–1561` | Prints `ACCEPT \| [<lexeme>] \| State: q<state> \| Token: <name> \| Class: <classification>\n` to `out` (the `scan_log`). |
| `dfa_write_acceptance(out, lexeme, kind, classification, state)` | `1563–1565` | `strlen` wrapper around `dfa_write_acceptance_span()`. |
| `dfa_report_error(out, collector, line, column, message)` | `1567–1577` | Formats `"Lexical error (line X, column Y): <message>"`, prints it to `stderr`, records `TOKEN_KIND_INVALID` in `collector`, and writes an `INVALID \| ...` row to `out` (`token_table`). |

---

## 6. Section 5: Lexer Implementation — File Loading & Scanning Blocks (Lines 1580–2073)

### 6.1 Trace & File-Loading Helpers (`lexer.c:1584-1643`)

| Function | Lines | Purpose |
| :--- | :---: | :--- |
| `write_trace_str` | `1584–1587` | Prints `<kind> \| Line X, Column Y \| Character: [<display>] \| Class: <classification>` using a preformatted string (used for multi-byte `ñ`/`Ñ`). |
| `write_transition_str` | `1589–1592` | Prints `DFA \| Line X, Column Y \| q<from> --[<display>]--> q<to>` using a preformatted string. |
| `write_trace` | `1594–1602` | Single-byte version of `write_trace_str`; translates `\n`, `\r`, `\t` into visible escapes `\\n`, `\\r`, `\\t`. |
| `write_transition` | `1604–1612` | Single-byte version of `write_transition_str`; escapes `\n`, `\r`, `\t`. |
| `append_char` | `1614–1627` | Grows `*buffer` dynamically (initial 64 bytes, doubling thereafter), appends 1 byte, and maintains NUL termination (`*length + 1 >= *capacity`). |
| `valid_source_extension` | `1629–1634` | Checks `length >= 5` and exact lowercase suffix `".rice"`. |

### 6.2 `lexer_read_source(const char *path, char **source, size_t *length)` (`lexer.c:1644-1713`)

Validates and loads the entire source file into memory before scanning begins:
1. **Extension check (`1652–1655`):** Rejects anything not ending in `.rice` via `READ_FAIL("%s", EXTENSION_ERROR_MESSAGE)`.
2. **Regular-file check (`1656–1659`):** Calls `stat(path, &metadata)` and checks `S_ISREG(metadata.st_mode)` to reject directories or missing files.
3. **Binary open (`1660–1664`):** Opens with `"rb"` so `\r\n` bytes are preserved verbatim for accurate column/trace reporting.
4. **Byte-by-byte validation loop (`1665–1700`):**
   - If byte is `0xC3`: reads next byte `c2`. If `c2` is `0xB1` (`ñ`) or `0x91` (`Ñ`), appends both bytes and increments `column` by **1** (display width, not 2). Otherwise ungets `c2` and fails with `"Input contains unsupported character..."`.
   - Rejects NUL (`\0`), control chars `< 32` other than `\t`, `\r`, `\n`, and bytes `> 126` with `"Input is not supported plain text..."`.
   - Appends valid ASCII bytes via `append_char()`, updating `line`/`column` (`\n` increments `line` and resets `column = 1`).
5. **Stream checks (`1701–1712`):** Checks `ferror(file)` and `fclose(file) != 0`; frees `*source` on any failure. Returns `1` on success, `0` on failure.

### 6.3 `lexer_scan()` — Overview & All 8 Scanning Blocks (`lexer.c:1715-2073`)

`lexer_scan()` maintains purely local cursor state:
- `pos`: 0-based byte offset in `source`
- `line`, `column`: 1-based current position (`ñ`/`Ñ` advances `pos += 2`, `column += 1`)
- `token_line`, `token_column`: captured at the start of each `while (pos < length)` iteration
- `errors`: count of lexical errors encountered

Each character `c = (unsigned char)source[pos]` enters an `if / continue` dispatch chain of **8 distinct blocks** in strict priority order:

#### Block 1: Whitespace Handling (`lexer.c:1726-1734`)
- **Trigger:** `dfa_char_class(c) == CLASS_WHITESPACE` (`' '`, `'\t'`, `'\r'`, `'\n'`).
- **Behavior:** Calls `dfa_step(STATE_START, c)` (returns `STATE_START = q0`), logs `SCAN` and `DFA` (`q0 --[c]--> q0`), advances `pos`, increments `line` & resets `column = 1` on `'\n'` (otherwise `++column`). Emits **no token** to `tokens` or `collector`.

#### Block 2: Line Comments `@` (`lexer.c:1736-1766`)
- **Trigger:** `c == '@'`.
- **Behavior:** Consumes characters in a `while` loop until `pos >= length`, `'\n'`, or `'\r'`.
  - `@` transitions `q0 --[@]--> q904` (`STATE_COMMENT`), logged with class `"COMMENT_MARKER"`.
  - Subsequent characters stay in `q904` (`CLASS` = `"COMMENT"`). If `ñ`/`Ñ` appears, it calls `dfa_step(state, ' ')` as a safe proxy for `q904 -> q904` while logging the 2-byte UTF-8 letter.
  - Emits `"LINE_COMMENT"` to `tokens`, `ACCEPT ... Token: LINE_COMMENT | Class: COMMENT` to `log`, and `TOKEN_KIND_LINE_COMMENT` (lexeme truncated to 255 bytes if longer) to `collector`.

#### Block 3: Leading Underscore Error `_` (`lexer.c:1768-1785`)
- **Trigger:** `dfa_char_class(c) == CLASS_UNDERSCORE`.
- **Behavior:** Identifiers cannot start with `_`. Logs `SCAN` (`UNDERSCORE`) and `DFA` (`q0 --[_]--> q905` `STATE_ERROR`), greedily consumes the rest of the invalid identifier (`dfa_is_identifier_part`, handling `ñ`/`Ñ` properly), reports `"Identifier must not begin with an underscore: '...'"` via `dfa_report_error()`, and increments `errors`.

#### Block 4: Words & Identifiers (`lexer.c:1787-1837`)
- **Trigger:** `dfa_is_identifier_start(source, pos, length)` (ASCII letter or `ñ`/`Ñ`).
- **Behavior:**
  1. Loops while `pos < length && dfa_is_identifier_part(source, pos, length)`.
  2. If `ñ`/`Ñ`: forces `next = STATE_IDENTIFIER (q900)` since no keyword contains `ñ`/`Ñ`, logs `LETTER` and `qState --[ñ]--> q900`, advances `pos += 2`, `column += 1`.
  3. Otherwise: calls `next = dfa_step(state, current)`, logs `SCAN` and `DFA`, advances `pos += 1`, `column += 1`.
  4. **Intermediate `PASS` logging (`1805–1811`):** If `log != NULL`, the new `state` is not `q900`, `dfa_find_accept(state) != NULL` (meaning the prefix so far is a complete reserved/noise word), **and** another identifier character immediately follows (`pos < length && dfa_is_identifier_part(...)`), it emits:
     `PASS   | [<prefix>] | State: q<state> | Token: <kind> | Class: <class>`
     This explains in the trace why a keyword like `BUO` inside `BUO1` was temporarily at an accepting state before continuing.
  5. **Acceptance (`1814–1835`):** Once the identifier ends, calls `accepted = dfa_find_accept(state)`.
     - If `accepted == NULL` (e.g., stopped on an incomplete trie prefix like `BU` at `q13` or `b` at `q94`), reassigns `state = STATE_IDENTIFIER (q900)` and emits `TOKEN_KIND_IDENTIFIER`.
     - If `accepted != NULL`, emits `accepted->kind` (`KEYWORD`, `RESERVED_WORD`, `BUILT_IN_OBJECT`, `BUILT_IN_METHOD`, `TRANSACTION_VERB`, `IGNORED_NOISE_WORD`, or `IDENTIFIER`).

#### Block 5: Numeric Literals & Digit-Leading Identifier Errors (`lexer.c:1839-1898`)
- **Trigger:** `dfa_char_class(c) == CLASS_DIGIT`.
- **Behavior:**
  1. Consumes integer digits: `q0 --[d]--> q901` (`STATE_INTEGER`), looping on `q901`.
  2. **2-character decimal lookahead (`1849–1861`):** Enters decimal fraction *only if* `pos + 1 < length && source[pos] == '.' && dfa_char_class(source[pos + 1]) == CLASS_DIGIT`.
     - Why: JAVArice uses `.` as the statement terminator (e.g., `1.`). Requiring a digit immediately after `.` guarantees `1.` tokenizes as `TOKEN_BUO_LITERAL ("1")` followed by `TOKEN_TERMINATOR (".")`, whereas `1.5` transitions `q901 --[.]--> q902` (`STATE_DECIMAL`) and consumes trailing digits as `TOKEN_NUMERO_LITERAL`.
  3. **Digit-leading identifier check (`1862–1880`):** If the number is immediately followed by `dfa_is_identifier_part(...)` (letters or `_`, e.g., `123user` or `1.5x`), consumes all trailing identifier chars, logs `INVALID_IDENTIFIER`, calls `dfa_report_error(..., "Identifier must not begin with a digit: '...'")`, writes `REJECT | [...] | State: q905 | No accepting token`, and increments `errors`.
  4. Otherwise looks up `dfa_find_accept(state)` (`q901` -> `TOKEN_BUO_LITERAL`, `q902` -> `TOKEN_NUMERO_LITERAL`), emits to `tokens`, `log`, and `collector`.

#### Block 6: Character Literals `'...'` (`lexer.c:1900-1975`)
- **Trigger:** `c == '\''`.
- **Behavior:** Walks `q0 --[']--> q906` (`STATE_CHAR`), then handles 5 cases:
  1. Immediate EOF or `\n`/`\r` (`1908–1912`): `"Unterminated character literal."`
  2. Immediate closing `'` (`1914–1921`): transitions `q906 --[']--> q905`, reports `"Empty character literal is not allowed."`
  3. Consumes 1 character (either 2-byte `ñ`/`Ñ` via proxy `'a'` or 1-byte ASCII) -> `q909` (`STATE_CHAR_READ`).
  4. If followed immediately by `'` (`1937–1957`): transitions `q909 --[']--> q908` (`STATE_CHAR_END`) and emits `TOKEN_KIND_LETRA_LITERAL`.
  5. Otherwise (`1957–1973`): scans to closing `'`, newline, or EOF; reports either `"Character literal may only contain a single character."` (if closing `'` found later on the line) or `"Unterminated character literal."`.

#### Block 7: String Literals `"..."` (`lexer.c:1977-2020`)
- **Trigger:** `c == '"'`.
- **Behavior:** Transitions `q0 --["]--> q903` (`STATE_STRING`), then loops until `\n`, `\r`, or EOF:
  - `ñ`/`Ñ` logs `STRING_CHARACTER` with self-loop `q903 -> q903` (`pos += 2`, `column += 1`).
  - ASCII characters step via `dfa_step(q903, current)`: non-quote chars stay in `q903`; `"` transitions to `STATE_STRING_END (q907)`, sets `terminated = 1`, and breaks.
  - If `!terminated`: reports `"Unterminated string literal."` and increments `errors`.
  - Otherwise emits `TOKEN_KIND_SALITA_LITERAL` (including surrounding quotes in `lexeme`).

#### Block 8: Operators, Delimiters, Punctuation & Unrecognized Symbols (`lexer.c:2022-2069`)
- **Trigger:** Fallback when none of Blocks 1–7 matched.
- **Behavior:**
  1. Calls `state = dfa_step(STATE_START, c)`.
  2. If `state == STATE_ERROR (q905)`: logs `DFA` transition to `q905`, reports `"Unrecognized character '...' (ASCII N)."` via `dfa_report_error()`, advances by 1, and increments `errors`.
  3. Otherwise logs `q0 --[c]--> q<state>` and performs **1-character lookahead (`2044–2054`)**:
     - If `pos + 1 < length`, computes `combined = dfa_step(state, second)`.
     - Upgrades to the 2-char token **only if** `combined >= 0 && dfa_find_accept(combined) != NULL` (upgrades `==`, `!=`, `>=`, `<=`, `&&`, `||`).
  4. Checks `accepted = dfa_find_accept(next_state)`:
     - If `NULL` (only happens for lone `&` at `q942` or lone `|` at `q944`): calls `dfa_report_error(..., "Invalid symbol transition.")`, writes `REJECT | [<lexeme>] | State: q<next_state> | No accepting token`, and increments `errors`.
     - If non-`NULL`: writes to `tokens`, `log` (`ACCEPT`), and `collector`.

#### Post-Loop EOF Emission (`lexer.c:2071-2072`)
After `while (pos < length)` finishes, `lexer_scan()` records:
```c
record_token(collector, &errors, TOKEN_KIND_EOF, "EOF", line, column);
```
Notice `TOKEN_KIND_EOF` is added **only** to `collector` (so it appears in `PARSER_TOKEN_STREAM`), **not** to the human-readable `token_table` or `scan_log`.

---

## 7. Section 6: Main Program & Output Report Assembly (Lines 2076–2232)

Guarded by `#ifndef PARSER_BUILD`:

- **`copy_stream(FILE *source, FILE *destination)` (`lexer.c:2081-2094`):** Rewinds `source` with `fseek(source, 0, SEEK_SET)` and copies 4,096-byte chunks until EOF. Returns `1` if `!ferror(source)` and all writes succeeded.
- **`main(int argc, char **argv)` (`lexer.c:2096-2231`):**
  1. Verifies `argc == 2`; otherwise prints `Usage: <prog> <source.rice>` and returns `EXIT_FAILURE`.
  2. Calls `lexer_read_source(argv[1], &source, &source_length)`. On failure, opens `Symbol Table`, writes `read_error_message` directly (no table headers), closes it, and returns `EXIT_FAILURE`.
  3. Opens two anonymous temporary files with `tmpfile()`: `scan_log` and `token_table`.
  4. Initializes `token_list`, runs `errors = lexer_scan(source, source_length, scan_log, token_table, &token_list)`, frees `source`, and flushes both temporary streams.
  5. Opens `Symbol Table` for writing and assembles its **three sections**:
     - **Section A (Token Table):** Header `TOKEN TYPE               | LEXEME` + dashed divider + `copy_stream(token_table, symbol_table)`.
     - **Section B (DFA Trace):** Legend (`ACCEPT`, `REJECT`, `PASS`) + `copy_stream(scan_log, symbol_table)`.
     - **Section C (Parser Token Stream):** Bounded by `PARSER_TOKEN_STREAM_BEGIN` and `PARSER_TOKEN_STREAM_END`. Each `Token` in `token_list` is formatted as:
       `<TOKEN_NAME>|<line>|<column>|<UPPERCASE_HEX_BYTES>\n`
       Encoding the lexeme in hex (`%02X` per byte) guarantees characters like `|` or quotes inside comments/strings cannot break field splitting in `parser.c`.
  6. Frees `token_list`, closes `Symbol Table`, and returns `EXIT_FAILURE` if `errors != 0` (printing error count to `stderr`) or `EXIT_SUCCESS` (`"Lexical analysis completed successfully..."`).

---

## 8. Deep-Dive Trace 1: How `BUO` Is Handled

Using `BUO` from Line 2, Column 1 of `assignments.rice` (`BUO bilang = 1.\r\n`):

### 8.1 Step-by-Step Execution

At entry to the `while (pos < length)` iteration (`lexer.c:1721`):
- `pos = 52`, `line = 2`, `column = 1`, `token_line = 2`, `token_column = 1`
- `c = (unsigned char)source[52] = 'B'` (`0x42`)

1. **Dispatch checks (`lexer.c:1726-1787`):**
   - Block 1 (`CLASS_WHITESPACE`): `'B'` is `CLASS_ALPHA` -> skipped.
   - Block 2 (`c == '@'`): false -> skipped.
   - Block 3 (`CLASS_UNDERSCORE`): false -> skipped.
   - Block 4 (`dfa_is_identifier_start(source, 52, 135)`): `dfa_is_filipino_letter` is `0`, `is_identifier_start('B')` is `1` -> **enters Block 4** (`start = 52`, `state = STATE_START (0)`).

2. **Inner `while` loop (`lexer.c:1790-1812`):**

| Iter | `pos` | `line:col` | Char | `dfa_is_filipino_letter` | DFA Call & Dispatch | Transition | Intermediate `PASS` Check (`1805–1811`) |
| :---: | :---: | :---: | :---: | :---: | :--- | :--- | :--- |
| 1 | `52` | `2:1` | `'B'` | `0` | `dfa_step(0, 'B')` -> `STATE_START` `case 'B'` | `q0 --[B]--> q12` (`WORD_B`) | `dfa_find_accept(12)` is `NULL` -> no `PASS` |
| 2 | `53` | `2:2` | `'U'` | `0` | `dfa_step(12, 'U')` -> `dfa_step_word(WORD_B, 'U')` | `q12 --[U]--> q13` (`WORD_BU`) | `dfa_find_accept(13)` is `NULL` -> no `PASS` |
| 3 | `54` | `2:3` | `'O'` | `0` | `dfa_step(13, 'O')` -> `dfa_step_word(WORD_BU, 'O')` | `q13 --[O]--> q14` (`WORD_BUO`) | `dfa_find_accept(14)` is **non-NULL** (`TOKEN_KW_BUO`), **but** `source[55] == ' '`, so `dfa_is_identifier_part(source, 55, 135)` is `0` -> **no `PASS`** |
| Exit | `55` | `2:4` | `' '` | `0` | `dfa_is_identifier_part` returns `0` | Loop terminates at `pos = 55` | — |

3. **Acceptance & Emission (`lexer.c:1814-1835`):**
   - `accepted = dfa_find_accept(14)` finds `accepting_states[3]`: `{ WORD_BUO, TOKEN_KIND_KW_BUO, "KEYWORD" }` (`lexer.c:260`).
   - `token_length = 55 - 52 = 3`; `lexeme` is allocated as `"BUO"`.
   - Since `accepted != NULL` (`1829–1833`):
     - `dfa_write_symbol(tokens, TOKEN_KIND_KW_BUO, "BUO")` writes:
       `TOKEN_KW_BUO             | BUO                                     `
     - `dfa_write_acceptance(log, "BUO", TOKEN_KIND_KW_BUO, "KEYWORD", 14)` writes:
       `ACCEPT | [BUO] | State: q14 | Token: TOKEN_KW_BUO | Class: KEYWORD`
     - `record_token(collector, &errors, TOKEN_KIND_KW_BUO, "BUO", 2, 1)` stores `{ TOKEN_KIND_KW_BUO, "BUO", 2, 1 }` in `token_list`, which `main()` later serializes as:
       `TOKEN_KW_BUO|2|1|42554F` (`'B'=0x42`, `'U'=0x55`, `'O'=0x4F`).
   - `free(lexeme)` and `continue` to next character (`' '` at `pos = 55`, `line = 2`, `column = 4`).

### 8.2 Three Contrast Cases Around `BUO`

Understanding these three variants clarifies the exact mechanics of the trie and fallback rules:

| Input | Path Through `dfa_step` | What Happens After the Loop | Final Token |
| :--- | :--- | :--- | :--- |
| **`BUO1`** *(keyword extended by digit/letter)* | `q0 --[B]--> q12 --[U]--> q13 --[O]--> q14`. At `pos` of `'1'`, `PASS` check (`1805`) **succeeds** (`q14` is accepting and `'1'` is an identifier part), logging:<br>`PASS   \| [BUO] \| State: q14 \| Token: TOKEN_KW_BUO \| Class: KEYWORD`<br>Then `dfa_step_word(WORD_BUO, '1')` (`431–432`) returns `STATE_IDENTIFIER (q900)`. | `dfa_find_accept(900)` returns `{ STATE_IDENTIFIER, TOKEN_KIND_IDENTIFIER, "IDENTIFIER" }`. | `TOKEN_IDENTIFIER` (`"BUO1"`), State `q900` |
| **`BU`** *(incomplete trie prefix)* | `q0 --[B]--> q12 --[U]--> q13` (`WORD_BU`). Loop exits at delimiter. | `dfa_find_accept(13)` returns `NULL`. Branch `1824–1828` reassigns `state = STATE_IDENTIFIER (q900)`. | `TOKEN_IDENTIFIER` (`"BU"`), State `q900` |
| **`buo`** *(lowercase)* | `q0 --[b]--> q94` (`WORD_b`). `dfa_step_word(WORD_b, 'u')` (`796–800`) only expects `'a'` (`bawas`/`bayaran`), so `default` returns `q900`. `'o'` stays in `q900`. | `dfa_find_accept(900)` returns `TOKEN_IDENTIFIER`. Confirms JAVArice keywords are strictly case-sensitive. | `TOKEN_IDENTIFIER` (`"buo"`), State `q900` |

---

## 9. Deep-Dive Trace 2: Complete Trace of `guideline_tests/assignments.rice`

### 9.1 Input File & Byte Layout

[`guideline_tests/assignments.rice`](file:///c:/A-UNIV/PPL/Lexical-Analyzer/guideline_tests/assignments.rice) is **135 bytes** long across **8 lines** with Windows CRLF (`0x0D 0x0A`) line endings:

```rice
@ Guideline: variable assignment using expressions
BUO bilang = 1.
bilang = bilang + 1.

ORDER { }
LUTO { }
HAIN { }
BAYAD { }
```

### 9.2 Phase 1: `lexer_read_source()` Execution

1. `valid_source_extension` verifies the last 5 chars are `".rice"`.
2. `stat()` confirms it is a regular file (`S_ISREG`).
3. Opens in `"rb"` mode and reads all 135 bytes. Every byte is printable ASCII (`0x20`–`0x7D`) or `\r` (`0x0D`) / `\n` (`0x0A`). No `0xC3` UTF-8 bytes appear.
4. `append_char()` grows the heap buffer `0 -> 64 -> 128 -> 256` bytes and stores `length = 135`.

### 9.3 Phase 2: Line-by-Line `lexer_scan()` Execution

- **Line 1 (`pos 0..51`): `@ Guideline: variable assignment using expressions\r\n`**
  - `pos 0` (`1:1`): `'@'` triggers **Block 2 (Comment)**. `q0 --[@]--> q904` (`COMMENT_MARKER`), then 49 characters (`' '` through `'s'`) self-loop `q904 --[c]--> q904` (`COMMENT`). Loop stops at `\r` (`pos 50`). Emits `LINE_COMMENT` (`1:1`).
  - `pos 50..51` (`1:51..52`): **Block 1 (Whitespace)** consumes `\r` (`q0 -> q0`, `col` -> 52) and `\n` (`q0 -> q0`, `line` -> 2, `col` -> 1).

- **Line 2 (`pos 52..68`): `BUO bilang = 1.\r\n`**
  - `BUO` (`2:1`): **Block 4** -> `q0 --[B]--> q12 --[U]--> q13 --[O]--> q14` -> `TOKEN_KW_BUO` (`KEYWORD`).
  - `' '` (`2:4`): **Block 1** -> `q0 -> q0`.
  - `bilang` (`2:5`): **Block 4** -> `'b'` enters `WORD_b` (`q0 --[b]--> q94`), `'i'` diverges via `dfa_step_word(WORD_b, 'i')` (`796–800`, expected `'a'`) to `STATE_IDENTIFIER (q900)`, and `'l'`, `'a'`, `'n'`, `'g'` self-loop in `q900` -> `TOKEN_IDENTIFIER` (`IDENTIFIER`).
  - `' '` (`2:11`): **Block 1** -> `q0 -> q0`.
  - `'='` (`2:12`): **Block 8** -> `q0 --[=]--> q934` (`SYMBOL_EQUAL`). Lookahead checks `second = source[64] = ' '`; `dfa_step(934, ' ')` returns `-1`, so no 2-char upgrade (`==`) occurs -> `TOKEN_ASSIGNMENT` (`OPERATOR`).
  - `' '` (`2:13`): **Block 1** -> `q0 -> q0`.
  - `'1'` (`2:14`): **Block 5** -> `q0 --[1]--> q901` (`STATE_INTEGER`). Next char `source[66]` is `'.'`, **but** `source[67]` is `'\r'`, so `dfa_char_class('\r') == CLASS_WHITESPACE != CLASS_DIGIT`. The decimal lookahead (`1849`) fails intentionally, leaving `'.'` untouched -> `TOKEN_BUO_LITERAL` (`INTEGER_LITERAL`).
  - `'.'` (`2:15`): **Block 8** -> `q0 --[.]--> q920` (`SYMBOL_DOT`). Lookahead checks `'\r'`, `dfa_step(920, '\r') == -1` -> `TOKEN_TERMINATOR` (`PUNCTUATION`).
  - `\r\n` (`2:16..17`): **Block 1** -> `line` becomes `3`, `column` resets to `1`.

- **Line 3 (`pos 69..90`): `bilang = bilang + 1.\r\n`**
  - `bilang` (`3:1`): `q0 --[b]--> q94 --[i,l,a,n,g]--> q900` -> `TOKEN_IDENTIFIER`.
  - `'='` (`3:8`): `q0 --[=]--> q934` -> `TOKEN_ASSIGNMENT`.
  - `bilang` (`3:10`): `q0 --[b]--> q94 --[i,l,a,n,g]--> q900` -> `TOKEN_IDENTIFIER`.
  - `'+'` (`3:17`): **Block 8** -> `q0 --[+]--> q927` (`SYMBOL_PLUS`) -> `TOKEN_OP_ADD` (`ARITHMETIC_OPERATOR`).
  - `'1'` (`3:19`): **Block 5** -> `q0 --[1]--> q901` (again stops before `'.'` followed by `'\r'`) -> `TOKEN_BUO_LITERAL`.
  - `'.'` (`3:20`): **Block 8** -> `q0 --[.]--> q920` -> `TOKEN_TERMINATOR`.
  - `\r\n` (`3:21..22`): **Block 1** -> `line` becomes `4`, `column` resets to `1`.

- **Line 4 (`pos 91..92`): `\r\n`**
  - Blank line: **Block 1** consumes `\r` (`4:1`) and `\n` (`4:2`), advancing `line` to `5` and `column` to `1`. No tokens emitted.

- **Lines 5–8 (`pos 93..134`): Transaction Phase Blocks**
  Each line has `<VERB> { }\r\n`:
  - **Line 5 (`ORDER`):** `q0 --[O]--> q136 --[R]--> q137 --[D]--> q138 --[E]--> q139 --[R]--> q140` (`TOKEN_RES_ORDER`, `TRANSACTION_VERB`), followed by `{` (`q925`, `TOKEN_LBRACE`) and `}` (`q926`, `TOKEN_RBRACE`).
  - **Line 6 (`LUTO`):** Shares `WORD_L (q1)` with `LETRA`, then `q1 --[U]--> q141 --[T]--> q142 --[O]--> q143` (`TOKEN_RES_LUTO`, `TRANSACTION_VERB`), `{` (`q925`), `}` (`q926`).
  - **Line 7 (`HAIN`):** Shares `WORD_H (q35)` and `WORD_HA (q144)` with `HABANG`/`HANGGANG`/`HAKBANG`, then `q144 --[I]--> q145 --[N]--> q146` (`TOKEN_RES_HAIN`, `TRANSACTION_VERB`), `{` (`q925`), `}` (`q926`).
  - **Line 8 (`BAYAD`):** Shares `WORD_B (q12)` with `BUO` and `WORD_BA (q147)` with `BASA`, then `q147 --[Y]--> q148 --[A]--> q149 --[D]--> q150` (`TOKEN_RES_BAYAD`, `TRANSACTION_VERB`), `{` (`q925`), `}` (`q926`), and trailing `\r\n` advancing `line` to `9`, `column` to `1`.

- **Post-Loop EOF:**
  - `pos == 135 == length` exits `while (pos < length)`.
  - `record_token(collector, &errors, TOKEN_KIND_EOF, "EOF", 9, 1)` appends the final `TOKEN_EOF` record.
  - `lexer_scan()` returns `errors = 0`.

### 9.4 Complete Verified `Symbol Table` Output

Running `lexer.exe .\guideline_tests\assignments.rice` exits with `0` and produces the exact `Symbol Table` below (24 token rows, full DFA transition trace, and 25 parser stream records):

#### Part 1: Human-Readable Token Table
```text
TOKEN TYPE               | LEXEME
------------------------ | ----------------------------------------
LINE_COMMENT             | @ Guideline: variable assignment using expressions
TOKEN_KW_BUO             | BUO                                     
TOKEN_IDENTIFIER         | bilang                                  
TOKEN_ASSIGNMENT         | =                                       
TOKEN_BUO_LITERAL        | 1                                       
TOKEN_TERMINATOR         | .                                       
TOKEN_IDENTIFIER         | bilang                                  
TOKEN_ASSIGNMENT         | =                                       
TOKEN_IDENTIFIER         | bilang                                  
TOKEN_OP_ADD             | +                                       
TOKEN_BUO_LITERAL        | 1                                       
TOKEN_TERMINATOR         | .                                       
TOKEN_RES_ORDER          | ORDER                                   
TOKEN_LBRACE             | {                                       
TOKEN_RBRACE             | }                                       
TOKEN_RES_LUTO           | LUTO                                    
TOKEN_LBRACE             | {                                       
TOKEN_RBRACE             | }                                       
TOKEN_RES_HAIN           | HAIN                                    
TOKEN_LBRACE             | {                                       
TOKEN_RBRACE             | }                                       
TOKEN_RES_BAYAD          | BAYAD                                   
TOKEN_LBRACE             | {                                       
TOKEN_RBRACE             | }                                       
```

#### Part 2: Character-by-Character Scan & DFA Transitions (Verified Trace)

*(Line 1's 49 interior comment characters all repeat `SCAN | ... | Class: COMMENT` and `DFA | ... | q904 --[c]--> q904`; abbreviated inside Line 1 below for readability, with Lines 2–8 reproduced verbatim.)*

```text
CHARACTER-BY-CHARACTER SCAN AND DFA TRANSITIONS
ACCEPT rows show the final accepting state and token category.
REJECT rows show lexemes that reached no accepting token state.
PASS rows show intermediate accepting states for multi-character lexemes.
SCAN | Line 1, Column 1 | Character: [@] | Class: COMMENT_MARKER
DFA | Line 1, Column 1 | q0 --[@]--> q904
SCAN | Line 1, Column 2 | Character: [ ] | Class: COMMENT
DFA | Line 1, Column 2 | q904 --[ ]--> q904
... (Columns 3–49: each character scanned as COMMENT, q904 --[c]--> q904) ...
SCAN | Line 1, Column 50 | Character: [s] | Class: COMMENT
DFA | Line 1, Column 50 | q904 --[s]--> q904
ACCEPT | [@ Guideline: variable assignment using expressions] | State: q904 | Token: LINE_COMMENT | Class: COMMENT
SCAN | Line 1, Column 51 | Character: [\r] | Class: WHITESPACE
DFA | Line 1, Column 51 | q0 --[\r]--> q0
SCAN | Line 1, Column 52 | Character: [\n] | Class: WHITESPACE
DFA | Line 1, Column 52 | q0 --[\n]--> q0
SCAN | Line 2, Column 1 | Character: [B] | Class: LETTER
DFA | Line 2, Column 1 | q0 --[B]--> q12
SCAN | Line 2, Column 2 | Character: [U] | Class: LETTER
DFA | Line 2, Column 2 | q12 --[U]--> q13
SCAN | Line 2, Column 3 | Character: [O] | Class: LETTER
DFA | Line 2, Column 3 | q13 --[O]--> q14
ACCEPT | [BUO] | State: q14 | Token: TOKEN_KW_BUO | Class: KEYWORD
SCAN | Line 2, Column 4 | Character: [ ] | Class: WHITESPACE
DFA | Line 2, Column 4 | q0 --[ ]--> q0
SCAN | Line 2, Column 5 | Character: [b] | Class: LETTER
DFA | Line 2, Column 5 | q0 --[b]--> q94
SCAN | Line 2, Column 6 | Character: [i] | Class: LETTER
DFA | Line 2, Column 6 | q94 --[i]--> q900
SCAN | Line 2, Column 7 | Character: [l] | Class: LETTER
DFA | Line 2, Column 7 | q900 --[l]--> q900
SCAN | Line 2, Column 8 | Character: [a] | Class: LETTER
DFA | Line 2, Column 8 | q900 --[a]--> q900
SCAN | Line 2, Column 9 | Character: [n] | Class: LETTER
DFA | Line 2, Column 9 | q900 --[n]--> q900
SCAN | Line 2, Column 10 | Character: [g] | Class: LETTER
DFA | Line 2, Column 10 | q900 --[g]--> q900
ACCEPT | [bilang] | State: q900 | Token: TOKEN_IDENTIFIER | Class: IDENTIFIER
SCAN | Line 2, Column 11 | Character: [ ] | Class: WHITESPACE
DFA | Line 2, Column 11 | q0 --[ ]--> q0
SCAN | Line 2, Column 12 | Character: [=] | Class: SYMBOL
DFA | Line 2, Column 12 | q0 --[=]--> q934
ACCEPT | [=] | State: q934 | Token: TOKEN_ASSIGNMENT | Class: OPERATOR
SCAN | Line 2, Column 13 | Character: [ ] | Class: WHITESPACE
DFA | Line 2, Column 13 | q0 --[ ]--> q0
SCAN | Line 2, Column 14 | Character: [1] | Class: DIGIT
DFA | Line 2, Column 14 | q0 --[1]--> q901
ACCEPT | [1] | State: q901 | Token: TOKEN_BUO_LITERAL | Class: INTEGER_LITERAL
SCAN | Line 2, Column 15 | Character: [.] | Class: SYMBOL
DFA | Line 2, Column 15 | q0 --[.]--> q920
ACCEPT | [.] | State: q920 | Token: TOKEN_TERMINATOR | Class: PUNCTUATION
SCAN | Line 2, Column 16 | Character: [\r] | Class: WHITESPACE
DFA | Line 2, Column 16 | q0 --[\r]--> q0
SCAN | Line 2, Column 17 | Character: [\n] | Class: WHITESPACE
DFA | Line 2, Column 17 | q0 --[\n]--> q0
SCAN | Line 3, Column 1 | Character: [b] | Class: LETTER
DFA | Line 3, Column 1 | q0 --[b]--> q94
SCAN | Line 3, Column 2 | Character: [i] | Class: LETTER
DFA | Line 3, Column 2 | q94 --[i]--> q900
SCAN | Line 3, Column 3 | Character: [l] | Class: LETTER
DFA | Line 3, Column 3 | q900 --[l]--> q900
SCAN | Line 3, Column 4 | Character: [a] | Class: LETTER
DFA | Line 3, Column 4 | q900 --[a]--> q900
SCAN | Line 3, Column 5 | Character: [n] | Class: LETTER
DFA | Line 3, Column 5 | q900 --[n]--> q900
SCAN | Line 3, Column 6 | Character: [g] | Class: LETTER
DFA | Line 3, Column 6 | q900 --[g]--> q900
ACCEPT | [bilang] | State: q900 | Token: TOKEN_IDENTIFIER | Class: IDENTIFIER
SCAN | Line 3, Column 7 | Character: [ ] | Class: WHITESPACE
DFA | Line 3, Column 7 | q0 --[ ]--> q0
SCAN | Line 3, Column 8 | Character: [=] | Class: SYMBOL
DFA | Line 3, Column 8 | q0 --[=]--> q934
ACCEPT | [=] | State: q934 | Token: TOKEN_ASSIGNMENT | Class: OPERATOR
SCAN | Line 3, Column 9 | Character: [ ] | Class: WHITESPACE
DFA | Line 3, Column 9 | q0 --[ ]--> q0
SCAN | Line 3, Column 10 | Character: [b] | Class: LETTER
DFA | Line 3, Column 10 | q0 --[b]--> q94
SCAN | Line 3, Column 11 | Character: [i] | Class: LETTER
DFA | Line 3, Column 11 | q94 --[i]--> q900
SCAN | Line 3, Column 12 | Character: [l] | Class: LETTER
DFA | Line 3, Column 12 | q900 --[l]--> q900
SCAN | Line 3, Column 13 | Character: [a] | Class: LETTER
DFA | Line 3, Column 13 | q900 --[a]--> q900
SCAN | Line 3, Column 14 | Character: [n] | Class: LETTER
DFA | Line 3, Column 14 | q900 --[n]--> q900
SCAN | Line 3, Column 15 | Character: [g] | Class: LETTER
DFA | Line 3, Column 15 | q900 --[g]--> q900
ACCEPT | [bilang] | State: q900 | Token: TOKEN_IDENTIFIER | Class: IDENTIFIER
SCAN | Line 3, Column 16 | Character: [ ] | Class: WHITESPACE
DFA | Line 3, Column 16 | q0 --[ ]--> q0
SCAN | Line 3, Column 17 | Character: [+] | Class: SYMBOL
DFA | Line 3, Column 17 | q0 --[+]--> q927
ACCEPT | [+] | State: q927 | Token: TOKEN_OP_ADD | Class: ARITHMETIC_OPERATOR
SCAN | Line 3, Column 18 | Character: [ ] | Class: WHITESPACE
DFA | Line 3, Column 18 | q0 --[ ]--> q0
SCAN | Line 3, Column 19 | Character: [1] | Class: DIGIT
DFA | Line 3, Column 19 | q0 --[1]--> q901
ACCEPT | [1] | State: q901 | Token: TOKEN_BUO_LITERAL | Class: INTEGER_LITERAL
SCAN | Line 3, Column 20 | Character: [.] | Class: SYMBOL
DFA | Line 3, Column 20 | q0 --[.]--> q920
ACCEPT | [.] | State: q920 | Token: TOKEN_TERMINATOR | Class: PUNCTUATION
SCAN | Line 3, Column 21 | Character: [\r] | Class: WHITESPACE
DFA | Line 3, Column 21 | q0 --[\r]--> q0
SCAN | Line 3, Column 22 | Character: [\n] | Class: WHITESPACE
DFA | Line 3, Column 22 | q0 --[\n]--> q0
SCAN | Line 4, Column 1 | Character: [\r] | Class: WHITESPACE
DFA | Line 4, Column 1 | q0 --[\r]--> q0
SCAN | Line 4, Column 2 | Character: [\n] | Class: WHITESPACE
DFA | Line 4, Column 2 | q0 --[\n]--> q0
SCAN | Line 5, Column 1 | Character: [O] | Class: LETTER
DFA | Line 5, Column 1 | q0 --[O]--> q136
SCAN | Line 5, Column 2 | Character: [R] | Class: LETTER
DFA | Line 5, Column 2 | q136 --[R]--> q137
SCAN | Line 5, Column 3 | Character: [D] | Class: LETTER
DFA | Line 5, Column 3 | q137 --[D]--> q138
SCAN | Line 5, Column 4 | Character: [E] | Class: LETTER
DFA | Line 5, Column 4 | q138 --[E]--> q139
SCAN | Line 5, Column 5 | Character: [R] | Class: LETTER
DFA | Line 5, Column 5 | q139 --[R]--> q140
ACCEPT | [ORDER] | State: q140 | Token: TOKEN_RES_ORDER | Class: TRANSACTION_VERB
SCAN | Line 5, Column 6 | Character: [ ] | Class: WHITESPACE
DFA | Line 5, Column 6 | q0 --[ ]--> q0
SCAN | Line 5, Column 7 | Character: [{] | Class: SYMBOL
DFA | Line 5, Column 7 | q0 --[{]--> q925
ACCEPT | [{] | State: q925 | Token: TOKEN_LBRACE | Class: DELIMITER
SCAN | Line 5, Column 8 | Character: [ ] | Class: WHITESPACE
DFA | Line 5, Column 8 | q0 --[ ]--> q0
SCAN | Line 5, Column 9 | Character: [}] | Class: SYMBOL
DFA | Line 5, Column 9 | q0 --[}]--> q926
ACCEPT | [}] | State: q926 | Token: TOKEN_RBRACE | Class: DELIMITER
SCAN | Line 5, Column 10 | Character: [\r] | Class: WHITESPACE
DFA | Line 5, Column 10 | q0 --[\r]--> q0
SCAN | Line 5, Column 11 | Character: [\n] | Class: WHITESPACE
DFA | Line 5, Column 11 | q0 --[\n]--> q0
SCAN | Line 6, Column 1 | Character: [L] | Class: LETTER
DFA | Line 6, Column 1 | q0 --[L]--> q1
SCAN | Line 6, Column 2 | Character: [U] | Class: LETTER
DFA | Line 6, Column 2 | q1 --[U]--> q141
SCAN | Line 6, Column 3 | Character: [T] | Class: LETTER
DFA | Line 6, Column 3 | q141 --[T]--> q142
SCAN | Line 6, Column 4 | Character: [O] | Class: LETTER
DFA | Line 6, Column 4 | q142 --[O]--> q143
ACCEPT | [LUTO] | State: q143 | Token: TOKEN_RES_LUTO | Class: TRANSACTION_VERB
SCAN | Line 6, Column 5 | Character: [ ] | Class: WHITESPACE
DFA | Line 6, Column 5 | q0 --[ ]--> q0
SCAN | Line 6, Column 6 | Character: [{] | Class: SYMBOL
DFA | Line 6, Column 6 | q0 --[{]--> q925
ACCEPT | [{] | State: q925 | Token: TOKEN_LBRACE | Class: DELIMITER
SCAN | Line 6, Column 7 | Character: [ ] | Class: WHITESPACE
DFA | Line 6, Column 7 | q0 --[ ]--> q0
SCAN | Line 6, Column 8 | Character: [}] | Class: SYMBOL
DFA | Line 6, Column 8 | q0 --[}]--> q926
ACCEPT | [}] | State: q926 | Token: TOKEN_RBRACE | Class: DELIMITER
SCAN | Line 6, Column 9 | Character: [\r] | Class: WHITESPACE
DFA | Line 6, Column 9 | q0 --[\r]--> q0
SCAN | Line 6, Column 10 | Character: [\n] | Class: WHITESPACE
DFA | Line 6, Column 10 | q0 --[\n]--> q0
SCAN | Line 7, Column 1 | Character: [H] | Class: LETTER
DFA | Line 7, Column 1 | q0 --[H]--> q35
SCAN | Line 7, Column 2 | Character: [A] | Class: LETTER
DFA | Line 7, Column 2 | q35 --[A]--> q144
SCAN | Line 7, Column 3 | Character: [I] | Class: LETTER
DFA | Line 7, Column 3 | q144 --[I]--> q145
SCAN | Line 7, Column 4 | Character: [N] | Class: LETTER
DFA | Line 7, Column 4 | q145 --[N]--> q146
ACCEPT | [HAIN] | State: q146 | Token: TOKEN_RES_HAIN | Class: TRANSACTION_VERB
SCAN | Line 7, Column 5 | Character: [ ] | Class: WHITESPACE
DFA | Line 7, Column 5 | q0 --[ ]--> q0
SCAN | Line 7, Column 6 | Character: [{] | Class: SYMBOL
DFA | Line 7, Column 6 | q0 --[{]--> q925
ACCEPT | [{] | State: q925 | Token: TOKEN_LBRACE | Class: DELIMITER
SCAN | Line 7, Column 7 | Character: [ ] | Class: WHITESPACE
DFA | Line 7, Column 7 | q0 --[ ]--> q0
SCAN | Line 7, Column 8 | Character: [}] | Class: SYMBOL
DFA | Line 7, Column 8 | q0 --[}]--> q926
ACCEPT | [}] | State: q926 | Token: TOKEN_RBRACE | Class: DELIMITER
SCAN | Line 7, Column 9 | Character: [\r] | Class: WHITESPACE
DFA | Line 7, Column 9 | q0 --[\r]--> q0
SCAN | Line 7, Column 10 | Character: [\n] | Class: WHITESPACE
DFA | Line 7, Column 10 | q0 --[\n]--> q0
SCAN | Line 8, Column 1 | Character: [B] | Class: LETTER
DFA | Line 8, Column 1 | q0 --[B]--> q12
SCAN | Line 8, Column 2 | Character: [A] | Class: LETTER
DFA | Line 8, Column 2 | q12 --[A]--> q147
SCAN | Line 8, Column 3 | Character: [Y] | Class: LETTER
DFA | Line 8, Column 3 | q147 --[Y]--> q148
SCAN | Line 8, Column 4 | Character: [A] | Class: LETTER
DFA | Line 8, Column 4 | q148 --[A]--> q149
SCAN | Line 8, Column 5 | Character: [D] | Class: LETTER
DFA | Line 8, Column 5 | q149 --[D]--> q150
ACCEPT | [BAYAD] | State: q150 | Token: TOKEN_RES_BAYAD | Class: TRANSACTION_VERB
SCAN | Line 8, Column 6 | Character: [ ] | Class: WHITESPACE
DFA | Line 8, Column 6 | q0 --[ ]--> q0
SCAN | Line 8, Column 7 | Character: [{] | Class: SYMBOL
DFA | Line 8, Column 7 | q0 --[{]--> q925
ACCEPT | [{] | State: q925 | Token: TOKEN_LBRACE | Class: DELIMITER
SCAN | Line 8, Column 8 | Character: [ ] | Class: WHITESPACE
DFA | Line 8, Column 8 | q0 --[ ]--> q0
SCAN | Line 8, Column 9 | Character: [}] | Class: SYMBOL
DFA | Line 8, Column 9 | q0 --[}]--> q926
ACCEPT | [}] | State: q926 | Token: TOKEN_RBRACE | Class: DELIMITER
SCAN | Line 8, Column 10 | Character: [\r] | Class: WHITESPACE
DFA | Line 8, Column 10 | q0 --[\r]--> q0
SCAN | Line 8, Column 11 | Character: [\n] | Class: WHITESPACE
DFA | Line 8, Column 11 | q0 --[\n]--> q0
```

#### Part 3: Machine-Readable Parser Token Stream (`PARSER_TOKEN_STREAM`)
```text
PARSER_TOKEN_STREAM_BEGIN
LINE_COMMENT|1|1|402047756964656C696E653A207661726961626C652061737369676E6D656E74207573696E672065787072657373696F6E73
TOKEN_KW_BUO|2|1|42554F
TOKEN_IDENTIFIER|2|5|62696C616E67
TOKEN_ASSIGNMENT|2|12|3D
TOKEN_BUO_LITERAL|2|14|31
TOKEN_TERMINATOR|2|15|2E
TOKEN_IDENTIFIER|3|1|62696C616E67
TOKEN_ASSIGNMENT|3|8|3D
TOKEN_IDENTIFIER|3|10|62696C616E67
TOKEN_OP_ADD|3|17|2B
TOKEN_BUO_LITERAL|3|19|31
TOKEN_TERMINATOR|3|20|2E
TOKEN_RES_ORDER|5|1|4F52444552
TOKEN_LBRACE|5|7|7B
TOKEN_RBRACE|5|9|7D
TOKEN_RES_LUTO|6|1|4C55544F
TOKEN_LBRACE|6|6|7B
TOKEN_RBRACE|6|8|7D
TOKEN_RES_HAIN|7|1|4841494E
TOKEN_LBRACE|7|6|7B
TOKEN_RBRACE|7|8|7D
TOKEN_RES_BAYAD|8|1|4241594144
TOKEN_LBRACE|8|7|7B
TOKEN_RBRACE|8|9|7D
TOKEN_EOF|9|1|454F46
PARSER_TOKEN_STREAM_END
```
