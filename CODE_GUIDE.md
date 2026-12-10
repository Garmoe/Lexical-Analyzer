# JAVARICE: Lexer Code Guide
**Finite-Automaton Lexical Analyzer**

---

## Contents

1. [Purpose and Scope](#1-purpose-and-scope)
2. [Architecture and Source Layout](#2-architecture-and-source-layout)
3. [Input, Scanning, and Output](#3-input-scanning-and-output)
4. [DFA and Token Reference](#4-dfa-and-token-reference)
5. [Scanning Walkthroughs](#5-scanning-walkthroughs)
6. [Build, Run, and Verify](#6-build-run-and-verify)
7. [Where to Make Changes](#7-where-to-make-changes)

---

## 1. Purpose and Scope

The JAVArice lexer reads a `.rice` source file and groups its characters into
tokens such as keywords, identifiers, literals, operators, delimiters,
comments, and invalid input. It uses a deterministic finite automaton (DFA)
to recognize words and symbols.

This guide explains the implementation in [`lexer.c`](./lexer.c). The lexer
performs **lexical analysis only**: it does not parse statements, build an
abstract syntax tree (AST), or check runtime types.
The separate recursive-descent parser is documented in
[`PARSER_CODE_GUIDE.md`](./PARSER_CODE_GUIDE.md).

> **Output note:** `Symbol Table` is the report filename, not a variable
> symbol table. It contains a readable token table and DFA trace, followed
> by a machine-readable token stream consumed by the parser.

## 2. Architecture and Source Layout

### 2.1 Processing flow

```text
Source path
    |
    v
Validate .rice extension, regular-file status, and supported characters
    |
    v
Read source into a dynamically allocated buffer
    |
    v
lexer_scan()
    |
    +--> DFA transitions and token recognition
    +--> Temporary token-table stream
    +--> Temporary character/transition trace
    |
    v
main() assembles "Symbol Table"
    |
    +--> Human-readable token table
    +--> DFA trace
    +--> PARSER_TOKEN_STREAM section
```

### 2.2 Files

| File                                                           | Role                                                                                                                  |
| :------------------------------------------------------------- | :-------------------------------------------------------------------------------------------------------------------- |
| [`lexer.c`](./lexer.c)                                         | Self-contained C implementation: token definitions, DFA, input validation, scanning, report generation, and `main()`. |
| [`program.rice`](./program.rice)                               | Example source demonstrating the loop forms and `PILI`/`KASO`/`IBA` selection.                                        |
| [`program_error_handling.rice`](./program_error_handling.rice) | Demonstrates lexical diagnostics, including invalid input.                                                            |
| [`program_invalid.rice`](./program_invalid.rice)               | Demonstrates invalid tokens and symbol transitions.                                                                   |
| `Symbol Table`                                                 | Generated token, trace, and parser-stream report.                                                                     |
| [`LEXER_TRANSITION_DIAGRAM.txt`](./LEXER_TRANSITION_DIAGRAM.txt) | Static lexer DFA transition reference.                                                                                 |
| [`parser.c`](./parser.c)                                       | Recursive-descent syntax analyzer; consumes the parser token stream from `Symbol Table`.                               |
| [`PARSER_CODE_GUIDE.md`](./PARSER_CODE_GUIDE.md)               | Parser grammar, token-stream contract, run instructions, and limitations.                                              |
| [`PARSER_TRANSITION_DIAGRAM.txt`](./PARSER_TRANSITION_DIAGRAM.txt) | Grammar-level transition diagrams mapped to the recursive-descent parser.                                               |
| [`run.bat`](./run.bat)                                         | Runs the lexer and then the parser, stopping if lexing fails.                                                           |

### 2.3 Source sections and key functions

The source is divided into six labeled sections:

| Section                 | Contents                                                                |
| :---------------------- | :---------------------------------------------------------------------- |
| 1. Token definitions    | `TokenKind`, `Token`, `TokenList`, and `AcceptingState`.                |
| 2. DFA declarations     | Character classes, state constants, and function declarations.          |
| 3. Lexer declarations   | Source-reading and scanning interfaces.                                 |
| 4. DFA implementation   | State transitions, accepting-state metadata, and report helpers.        |
| 5. Lexer implementation | Source loading, buffer management, and scanning loop.                   |
| 6. Main program         | Argument handling, temporary streams, report assembly, and exit status. |

| Function or data                                  | Responsibility                                                                          |
| :------------------------------------------------ | :-------------------------------------------------------------------------------------- |
| `dfa_step()`                                      | Dispatches a transition based on the current state and input character.                 |
| `dfa_step_word()` / `dfa_step_symbol()`           | Recognize word prefixes and single-/multi-character symbols.                            |
| `accepting_states[]` / `dfa_find_accept()`        | Map accepting DFA states to token kinds and classifications.                            |
| `lexer_read_source()`                             | Validates and loads the source file.                                                    |
| `lexer_scan()`                                    | Tracks source positions, recognizes lexemes, records output, and counts lexical errors. |
| `dfa_write_symbol*()` / `dfa_write_acceptance*()` | Format token-table rows and DFA acceptance records.                                     |
| `main()` / `copy_stream()`                        | Run the pipeline and combine temporary output streams into the report.                  |

## 3. Input, Scanning, and Output

### 3.1 Input rules

`lexer_read_source()` requires a lowercase `.rice` extension and a regular
file. The accepted source characters are printable ASCII, tab/newline/
carriage-return whitespace, and supported two-byte UTF-8 sequences for
`ñ` and `Ñ`. Unsupported bytes cause an input error.

Identifiers begin with an ASCII letter or `ñ`/`Ñ`; subsequent characters
may include letters, digits, underscores, and `ñ`/`Ñ`. The scanner reports
identifiers that begin with an underscore or digit as lexical errors.

### 3.2 Position and buffer tracking

`lexer_scan()` keeps scanner state in local variables rather than global
cursors:

| Value                        | Meaning                                         |
| :--------------------------- | :---------------------------------------------- |
| `pos`                        | Zero-based byte offset in the source buffer.    |
| `line`                       | One-based source line; incremented on `\n`.     |
| `column`                     | One-based source column; reset after `\n`.      |
| `token_line`, `token_column` | Starting position of the current lexeme.        |
| `errors`                     | Number of lexical errors found during scanning. |

The source buffer begins with a 64-byte capacity and grows as needed.
Multi-byte `ñ`/`Ñ` sequences advance the byte position by two and the
displayed column by one.

### 3.3 Report generation

The scanner writes to two temporary streams created with `tmpfile()`:

| Stream        | Contents                                                                       |
| :------------ | :----------------------------------------------------------------------------- |
| `token_table` | Formatted token rows, including `LINE_COMMENT` and `INVALID` entries.          |
| `scan_log`    | Character classes, DFA transitions, and `ACCEPT`, `PASS`, or `REJECT` records. |

After scanning, `main()` writes the token table and trace to `Symbol Table`,
then appends the parser token stream. The temporary streams are closed after
being copied. The lexer exits with status `0` when scanning has no lexical
errors and status `1` when an error occurs.

For invalid input files (for example, an unsupported extension or missing
file), the lexer prints a diagnostic and writes it to `Symbol Table` before
exiting with failure.

## 4. DFA and Token Reference

### 4.1 General and literal states

| State              | Value | Meaning                                 |
| :----------------- | ----: | :-------------------------------------- |
| `STATE_START`      | `0`   | DFA start state (`q0`).                 |
| `STATE_IDENTIFIER` | `900` | Identifier scanning state.              |
| `STATE_INTEGER`    | `901` | Integer literal (`BUO_LITERAL`).        |
| `STATE_DECIMAL`    | `902` | Decimal literal (`NUMERO_LITERAL`).     |
| `STATE_STRING`     | `903` | String body scanning state.             |
| `STATE_COMMENT`    | `904` | Line comment scanning state (`@...`).   |
| `STATE_ERROR`      | `905` | Error transition state.                 |
| `STATE_CHAR`       | `906` | Character literal body state.           |
| `STATE_STRING_END` | `907` | Accepting state for strings.            |
| `STATE_CHAR_END`   | `908` | Accepting state for character literals. |

Word states range from `WORD_L` (`1`) through `WORD_BASA` (`203`).
Symbol and operator states range from `SYMBOL_DOT` (`920`) through
`SYMBOL_PIPE_PIPE` (`945`). The `accepting_states` table maps accepting
states to token kinds and classifications.
See [`LEXER_TRANSITION_DIAGRAM.txt`](./LEXER_TRANSITION_DIAGRAM.txt) for the
static lexer transition reference.

### 4.2 Token categories

| Category                    | Lexemes                                                                                                                                                                                           |
| :-------------------------- | :------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| Keywords (19)               | `LETRA`, `SALITA`, `BUO`, `BASA`, `NUMERO`, `KUNDISYON`, `KUNG`, `KUNDI`, `ULIT`, `HABANG`, `HANGGANG`, `HAKBANG`, `PARA`, `PILI`, `KASO`, `IBA`, `HINTO`, `TULOY`, `WALA`                   |
| Other reserved words (20)   | `TAMA`, `MALI`, `KATUMBAS`, `ULAM`, `RESIBO`, `ORDER`, `LUTO`, `HAIN`, `BAYAD`, `ilagay`, `meron`, `kumuha`, `dagdag`, `bawas`, `kalkula`, `diskwento`, `bayaran`, `ilimbag`, `linisin`, `hatian` |
| Noise words (11)            | `po`, `na`, `lang`, `at`, `nang`, `ng`, `ang`, `ay`, `nito`, `opo`, `ngani`                                                                                                                       |
| Operators (17)              | `+`, `-`, `*`, `/`, `%`, `^`, `\`, `=`, `==`, `!=`, `>`, `>=`, `<`, `<=`, `!`, `&&`, `||`                                                                                                         |
| Delimiters and brackets (4) | `(`, `)`, `{`, `}`                                                                                                                                                                                |
| Other punctuation           | `.` terminator, `,` separator, `:` accessor                                                                                                                                                       |

The lexer also recognizes integer (`BUO_LITERAL`), decimal
(`NUMERO_LITERAL`), string (`SALITA_LITERAL`), and character
(`LETRA_LITERAL`) literals, line comments, invalid tokens, and EOF.

## 5. Scanning Walkthroughs

### 5.1 Keyword versus identifier: `BUO` and `BUOLALA`

`BUO` follows the word-prefix states `q0 -> q12 -> q13 -> q14`; `q14`
accepts it as the `BUO` keyword. When `L` follows that prefix in `BUOLALA`,
the word path falls back to `STATE_IDENTIFIER` (`q900`), so the entire word
is emitted as an identifier.

### 5.2 Decimal literal and statement terminator

For `120.00.`, the scanner uses lookahead to decide whether the first dot
belongs to the decimal. Since it is followed by a digit, `120.00` becomes a
`NUMERO_LITERAL`. The final dot is scanned separately as a
`TOKEN_TERMINATOR`.

### 5.3 Single- and multi-character operators

| Lexeme | State path           | Token              |
| :----- | :------------------- | :----------------- |
| `=`    | `q0 -> q934`         | `TOKEN_ASSIGNMENT` |
| `==`   | `q0 -> q934 -> q935` | `TOKEN_REL_EQ`     |
| `&&`   | `q0 -> q942 -> q943` | `TOKEN_LOGIC_AND`  |
| `:`    | `q0 -> q922`         | `TOKEN_ACCESSOR`   |

A lone `&` reaches a non-accepting state and is reported as a lexical error.

### 5.4 UTF-8 Filipino letter in an identifier

For a word such as `Kañin`, `dfa_is_filipino_letter()` recognizes the
two-byte UTF-8 encoding of `ñ`. It advances the source byte position by two
but counts the character as one display column.

### 5.5 Error reporting and recovery

Examples of scanner diagnostics:

| Input     | Result                                                       |
| :-------- | :----------------------------------------------------------- |
| `_presyo` | Error: identifiers cannot begin with an underscore.          |
| `123user` | Error: identifiers cannot begin with a digit.                |
| `~`       | Error: unrecognized character; the scanner advances past it. |
| `"Adobo`  | Error: unterminated string literal at end of line.           |

Lexical errors are written to `stderr`, recorded as `INVALID` rows, and
reflected in the process exit status.

## 6. Build, Run, and Verify

### 6.1 Compile

Compile from the project directory:

**Windows (GCC / MinGW / MSYS2):**

```powershell
gcc -std=c11 -Wall -Wextra -pedantic lexer.c -o lexer.exe
```

**macOS or Linux (Clang):**

```bash
clang -std=c11 -Wall -Wextra -pedantic lexer.c -o lexer
```

### 6.2 Run examples

| Example        | Windows command                             | Expected result                                  |
| :------------- | :------------------------------------------ | :----------------------------------------------- |
| Valid source   | `.\lexer.exe .\program.rice`                | Success message; exit status `0`.                |
| Error handling | `.\lexer.exe .\program_error_handling.rice` | Diagnostics and `INVALID` rows; exit status `1`. |
| Invalid tokens | `.\lexer.exe .\program_invalid.rice`        | Invalid-symbol diagnostics; exit status `1`.     |

The lexer requires exactly one input path and creates or replaces
`Symbol Table` in the current working directory.

### 6.3 Run the parser

The parser in [`parser.c`](./parser.c) is a separate recursive-descent syntax
analyzer. It reads the machine-readable token stream that section 6 appends to
`Symbol Table`; it does not rescan the `.rice` source. Run the lexer first:

```powershell
.\lexer.exe .\program.rice
gcc -std=c11 -Wall -Wextra -pedantic parser.c -o parser.exe
.\parser.exe
```

To select a report or enable tracing:

```powershell
.\parser.exe ".\Symbol Table" --trace
```

See [`PARSER_CODE_GUIDE.md`](./PARSER_CODE_GUIDE.md) for the parser grammar,
token-stream format, recovery behavior, and parser limitations.

## 7. Where to Make Changes

| Change                                  | Relevant code                                                                                                                 |
| :-------------------------------------- | :---------------------------------------------------------------------------------------------------------------------------- |
| Add a token kind                        | Add it to `TokenKind`, `accepting_states[]`, and `dfa_token_kind_name()`.                                                     |
| Add or edit a keyword/reserved word     | Update the word-state definitions, `dfa_step_word()`, initial dispatch in `dfa_step()`, and `accepting_states[]`.             |
| Add or edit an operator/symbol          | Update the `SYMBOL_*` states, `dfa_step()` start-state dispatch, `dfa_step_symbol()` when compound, and `accepting_states[]`. |
| Change identifier rules                 | Update identifier helper functions and the identifier branch in `lexer_scan()`.                                               |
| Change numeric literal rules            | Update the numeric scanning branch in `lexer_scan()`.                                                                         |
| Change strings, characters, or comments | Update the corresponding scanning branches in `lexer_scan()`.                                                                 |
| Change source-file constraints          | Update `valid_source_extension()` and `lexer_read_source()`.                                                                  |
| Change report formatting                | Update `dfa_write_symbol*()`, `dfa_write_acceptance*()`, and `main()`.                                                        |
