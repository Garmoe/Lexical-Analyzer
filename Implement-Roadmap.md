# JAVArice Implementation & Reconciliation Roadmap

**Audit Baseline:** 26-page JAVArice Language Specification PDF vs. current codebase ([`lexer.c`](./lexer.c), [`parser.c`](./parser.c), [`program.rice`](./program.rice), [`guideline_tests/`](./guideline_tests/), and repository docs).

## Locked-In Design Decisions

1. **Control-Flow Syntax (`PILI`/`KASO`/`IBA`, `HABANG`, `ULIT ... HABANG`):** Keep the current [`parser.c`](./parser.c) & test syntax as the source of truth — require colons after `KASO <literal>:` and `IBA:`, require parentheses in `HABANG (<expr>) <block>` and `ULIT <block> HABANG (<expr>)`, and omit any trailing `.` on `ULIT ... HABANG`. **Update the PDF to match.**
2. **Structural Grammar Differences:** **Update the PDF** to allow empty blocks `{ }`, `BASA` inside `<data_section>`, and `ULAM:bawas`. **Tighten [`parser.c`](./parser.c) and [`program.rice`](./program.rice)** to forbid trailing statements after `BAYAD` (so `BAYAD` remains the terminal program phase).
3. **Unimplemented Compiler Phases (AST, Types, Runtime, Semantic Checks):** Keep them in the PDF as the **language design specification**, explicitly label current tooling as **Lexical & Syntax Analysis only**, and fix factual lexer/diagram errors in the PDF.
4. **C Codebase Scope:** Keep `#include "lexer.c"` inside [`parser.c`](./parser.c) (guard `copy_stream()` with `#ifndef PARSER_BUILD` to remove the `-Wunused-function` warning), include [`lexer.c`](./lexer.c) dead-code/bug fixes + negated exponent (`2 ^ -3`) + post-`BAYAD` tightening in this roadmap, and **defer `parser.c` Section 4C issues** to the backlog in Part 3.

---

## Immediate Cleanup Completed

| Action | Target | Summary |
| :--- | :--- | :--- |
| **Dropped** | `CHANGES_SUMMARY.txt` | Removed false Sebesta Ch. 4 overhaul summary (contradicted [`lexer.c`](./lexer.c) and reported wrong error lines). |
| **Dropped** | `My-PLAN.md` | Removed obsolete plan describing unimplemented `getChar`/`addChar`/`lookup_keyword`/`lex` architecture. |
| **Dropped** | `My-PROGRESS.md` | Removed obsolete 100%-complete progress tracker for the unimplemented Sebesta overhaul. |
| **Dropped** | `MasterDocs.md` | Removed outdated 11-keyword draft (wrong operators, dot-notation `RESIBO.dagdag`, missing `HAIN`, etc.). |
| **Updated** | [`README.txt`](./README.txt) | Corrected input encoding (`ñ`/`Ñ`), identifier rules (`_`, `Ñ`/`ñ`), `LETRA` char literals, delimiter counts, and error rules. |
| **Updated** | [`PARSER_CODE_GUIDE.md`](./PARSER_CODE_GUIDE.md) | Added `-t`/`--no-prompt`, clarified `<output_stmt>` / `<power>` / post-`BAYAD` / `null_stmt` / 255-byte lexeme cap, linked this roadmap. |
| **Updated** | [`dfa_delimiters_brackets.dot`](./dfa_delimiters_brackets.dot) | Aligned states (`q0`–`q12`, restoring missing `q4`), labels, top-down layout, and `\n`/`\r` exclusions with PDF Figure 4. |

---

## PART 1: PDF SPECIFICATION CHANGES (Document-Only Edits)

*All items below require editing the source document for the 26-page JAVArice PDF. No C source files are modified by Part 1.*

### 1.1 Scope & Compiler-Stage Clarifications (PDF pp. 2, 16–22)

- **Add a clear Implementation Scope note in Introduction (p. 2) and §10–§12 (pp. 16–22):**
  - Clarify that the current compiler deliverable implements **Phase 1 (Lexical Analysis)** and **Phase 2 (Syntax Analysis / Recursive-Descent Parsing)** only.
  - Explicitly state that **AST construction** (pp. 2, 17), **static & strict type checking / fixed-point `NUMERO` arithmetic / memory allocation** (pp. 2, 16, 19, 22), **expression evaluation** (short-circuit `&&`/`||`, `/` decimal vs. `\` floor division, `WALA` operand restrictions, no chained relationals — pp. 16–19), **built-in object execution & arity checking** (`ULAM`, `RESIBO` — pp. 2, 7–8, 17–20), **loop-scope checking for `HINTO`/`TULOY`** (p. 21), and **transaction-phase statement restrictions** (pp. 2, 8–9) are **language design / semantic & runtime specifications** for future compiler stages rather than enforced by the current parser.

### 1.2 Control-Flow Grammar & Example Updates (PDF pp. 21, 24 — Decision 1)

| PDF Location | Current PDF Text / EBNF | Required PDF Update |
| :--- | :--- | :--- |
| **p. 21 (`PILI` example)** | `KASO 1 { ... }`, `KASO 2 { ... }`, `IBA { ... }` | Add colons: `KASO 1: { ... }`, `KASO 2: { ... }`, `IBA: { ... }`. |
| **p. 24 (`<case_clause>`, `<default_clause>`)** | `<case_clause> → KASO <literal> <block>`<br>`<default_clause> → IBA <block>` | `<case_clause> → KASO <literal> ":" <block>`<br>`<default_clause> → IBA ":" <block>` |
| **p. 21 (`HABANG` prose)** | `HABANG condition { ... }` | Require parentheses: `HABANG (condition) { ... }` |
| **p. 24 (`<iscovsgi>`)** | `<iscovsgi> → HABANG <expr> <block>` | Fix typo and require parens: `<while_loop> → HABANG "(" <expr> ")" <block>` |
| **p. 21 (`ULIT` prose & example)** | `ULIT { ... } HABANG condition.`<br>`} HABANG (dami_order > 0).` | Require parens and drop trailing period: `ULIT { ... } HABANG (condition)` and `} HABANG (dami_order > 0)` |
| **p. 24 (`<repeat_loop>` & example)** | `<repeat_loop> → ULIT <block> HABANG <expr> "."`<br>`} HABANG (dami_order < 3).` | `<repeat_loop> → ULIT <block> HABANG "(" <expr> ")"`<br>`} HABANG (dami_order < 3)` |

### 1.3 Structural Grammar & Built-in Method Updates (PDF pp. 8, 23, 24 — Decision 2)

| PDF Location | Current PDF Text / EBNF | Required PDF Update |
| :--- | :--- | :--- |
| **p. 23 (`<block>`, `<stmt_list>`)** | `<block> → "{" <stmt_list> "}"`<br>`<stmt_list> → <statement> { <statement> }` | Allow empty blocks: `<block> → "{" { <statement> } "}"` (or make `<stmt_list>` optional: `"{" [ <stmt_list> ] "}"`). |
| **p. 23 (`<data_stmt>`)** | `<data_stmt> → <declaration> \| <assignment> \| <method_stmt>` | Include `BASA` input statements: `<data_stmt> → <declaration> \| <assignment> \| <input_stmt> \| <method_stmt>`. |
| **p. 24 (`<ulam_method>`)** | `<ulam_method> → ilagay \| meron \| kumuha` | Add `bawas`: `<ulam_method> → ilagay \| meron \| kumuha \| bawas`. |
| **p. 8 (`bawas` row)** | Describes `bawas` only for the `RESIBO` queue. | Note that `bawas` is also accepted on `ULAM` (e.g., deducting inventory quantities via `ULAM:bawas(...)`). |
| **pp. 9, 23 (`<program>`)** | `<program> → <data_section> <order_phase> <luto_phase> <hain_phase> <bayad_phase>` | **Keep as-is.** Codebase (`parser.c` and `program.rice`) will be tightened in Part 2 to enforce this. |

### 1.4 Lexical, Diagram & Factual Accuracy Fixes (PDF pp. 3, 5–17, 23, 25–26)

1. **Character Set $\Sigma$ (p. 3, §1):** Add tab (`\t`), carriage return (`\r`), and newline (`\n`) to $\Sigma$, and clarify that printable ASCII characters (`32–126`, e.g., `?`, `$`, `#`, `;`, `~`) are valid inside `SALITA` strings, `LETRA` character literals, and `@` comments (needed by the PDF's own `"Magkano ang ibabayad? "` example on p. 24).
2. **Length Limits (p. 3 §2 & p. 15 §6):** Qualify *"Identifiers have no specified fixed length limit"* and *"Line comments have no specified fixed length limit"* by noting the current lexer/parser token-stream buffer caps `Token.lexeme` at **255 bytes** (characters beyond 255 bytes are truncated in the serialized parser token stream).
3. **Keyword vs. Reserved Word Diagram Labels (pp. 11 & 13):**
   - **Figure 2.2 (p. 11):** Change state `q_ilagay` label from `KW_ILAGAY` to `RW_ILAGAY` (consistent with the Reserved Words table on p. 7).
   - **Figure 2.4 (p. 13):** Change state `q_WALA` label from `RW_WALA` to `KW_WALA` (consistent with the Keywords table on p. 6).
4. **Whitespace / `BLANK` Tokenization (pp. 15 §7, 16 §8c, 26 `BLANK`):**
   - Replace *"are processed as whitespace tokens by the lexical analyzer... then skipped by the syntax analyzer"* with the actual behavior: whitespace characters update `line`/`column` trackers and are logged in the DFA scan trace, then **discarded by the lexer** without emitting a `BLANK` token to the Symbol Table or parser stream.
5. **Noise Word Placement (pp. 13 §5, 17 §10, 23 `<noise>`):**
   - Clarify that although `<order_phase>`–`<bayad_phase>` in §1 EBNF highlight `[ <noise> ]` before `{`, the lexer emits `TOKEN_NOISE_WORD` anywhere and the parser skips noise words between **any** syntactic tokens (consistent with p. 13 and p. 17).
6. **Token Classification Names (pp. 5–9, 15):**
   - Note that the lexer report refines Reserved Words and Delimiters into `BUILT_IN_OBJECT` (`ULAM`, `RESIBO`), `BUILT_IN_METHOD` (`ilagay`–`hatian`), `TRANSACTION_VERB` (`ORDER`, `LUTO`, `HAIN`, `BAYAD`), `PUNCTUATION` (`.`, `,`), `OPERATOR` (`:`), and `DELIMITER` (`(`, `)`, `{`, `}`).
7. **Built-in Method Signatures & String Concatenation (PDF Sections 4b & 10 — Option A Locked In):**
   - Keep `<arg_list>` flexible in the syntax grammar (`[ <arg_list> ]`), with exact arity and type enforcement deferred to Semantic Analysis, and pin the following exact language signatures in Sections 4b and 10:
     - **`+` operator:** Strictly overloaded for numeric addition (`BUO + BUO -> BUO`, `NUMERO + NUMERO -> NUMERO`) and `SALITA` concatenation (`SALITA + SALITA -> SALITA`) with no implicit coercion (matches [`guideline_tests/output.rice`](./guideline_tests/output.rice) and [`program.rice`](./program.rice)).
     - **`RESIBO:ilimbag`:** Overloaded for **0 args** (`RESIBO:ilimbag()`, receipt print) or **1 arg** (`RESIBO:ilimbag(expr)`, general console output).
     - **`ULAM:kumuha`:** **1 arg** — `ULAM:kumuha(SALITA item)` (menu lookup; distinct from `ULAM:bawas(SALITA item, BUO/NUMERO dami)`).
     - **`RESIBO:diskwento`:** **1 arg** — `RESIBO:diskwento(NUMERO porsyento)` (stateful discount on `RESIBO`'s current total; [`program.rice`](./program.rice) updated to match).
     - **`RESIBO:hatian`:** **1 arg** — `RESIBO:hatian(BUO bilang_tao)` (stateful split of `RESIBO`'s current total; [`program.rice`](./program.rice) updated to match).
8. **Tooling Pipeline Note (optional, p. 2 or appendix):** Mention the `.rice` source extension requirement and the `Symbol Table` / `PARSER_TOKEN_STREAM` handoff between `lexer.exe` and `parser.exe`.

---

## PART 2: CODEBASE CHANGES (Source, Tests & Build Hygiene)

*All items below target C source, test `.rice` files, and repository config. All Part 2 items are now completed and verified.*

### Phase 1: Parser Grammar & Sample Test Alignment (Non-Deferred Scope)

- [x] **Fix negated exponent parsing in [`parser.c`](./parser.c#L651-L662) (`parse_power`):**
  - Change the right-hand recursive call from `parse_power(p);` to `parse_unary(p);` so `<power> -> <primary> [ "^" <unary> ]` matches PDF pp. 17 & 25 and accepts `2 ^ -3` and `-a ^ 2` (and verify `2 ^ 3 ^ 2` still parses right-associatively via `parse_unary` -> `parse_power`!).
  - *Check:* Because `parse_unary()` calls `parse_power()`, changing `parse_power(p)` to `parse_unary(p)` preserves right-associativity (`2 ^ 3 ^ 2` -> `2 ^ (3 ^ 2)`) **and** enables `2 ^ -3` and `2 ^ !x`. Update the comment above `parse_power()` accordingly.
- [x] **Disallow trailing statements after `BAYAD` in [`parser.c`](./parser.c#L767-L779) (`parse_program`):**
  - Remove the `while (is_statement_start(current(p)->kind)) { parse_statement(p); }` block so `parse_bayad_phase(p)` is immediately followed by `expect(p, TOKEN_KIND_EOF, "Unexpected trailing tokens after program.");`.
  - Update the grammar comment to match `<program> -> <data_section> <order_phase> <luto_phase> <hain_phase> <bayad_phase>`.
- [x] **Update [`program.rice`](./program.rice):**
  - Move lines 69–106 (`HABANG`, `ULIT ... HABANG`, `PARA`, `PILI`/`KASO`/`IBA`, `ULAM:bawas`, `RESIBO:linisin`) inside the `BAYAD` phase so the sample program conforms to `<program>` ending at `BAYAD`.
  - Fix line 9: change `LETRA station = "A".` to `LETRA station = 'A'.` so single-quoted `LETRA` character literals are exercised.
  - **Applied Option A signature reconciliation:** Updated `RESIBO:diskwento` and `RESIBO:hatian` calls in [`program.rice`](./program.rice) to their 1-arg stateful forms (`RESIBO:diskwento(10.00).` and `RESIBO:hatian(bilang_tao).` with `BUO bilang_tao = 2.`) to match the pinned signatures in Part 1.4 item 7, while keeping `<arg_list>` flexible in [`parser.c`](./parser.c).
- [x] **Review [`guideline_tests/output.rice`](./guideline_tests/output.rice) & [`guideline_tests/error_recovery.rice`](./guideline_tests/error_recovery.rice):**
  - [`output.rice`](./guideline_tests/output.rice) kept unchanged (passes lexer and parser as-is).
  - Confirmed [`error_recovery.rice`](./guideline_tests/error_recovery.rice) lines 11–13 (`nfoaefnoan` etc. after `BAYAD { }`) continue to fail at `expect(p, TOKEN_KIND_EOF, ...)` as intended.

### Phase 2: Build Hygiene (Decision 4)

- [x] **Eliminate `-Wunused-function` warning while keeping `#include "lexer.c"`:**
  - Moved `copy_stream()` inside the `#ifndef PARSER_BUILD` guard in [`lexer.c`](./lexer.c).
  - Verified `gcc -std=c11 -Wall -Wextra -pedantic parser.c -o parser.exe` compiles with **0 warnings**.
- [x] **Update [`.gitignore`](./.gitignore):**
  - Added `parser.exe`.
  - Removed stale entries for the dropped files (`MasterDocs.md`, `CHANGES_SUMMARY.txt`, `My-Plan.md`, `My-Progress.md`).

### Phase 3: [`lexer.c`](./lexer.c) Dead-Code Cleanup & Bug Fixes

- [x] **Remove unused struct field `AcceptingState.ignored`** ([`lexer.c`](./lexer.c)): Never read anywhere in the codebase.
- [x] **Remove duplicate `.rice` extension check** ([`lexer.c`](./lexer.c)): Kept `lexer_read_source()` as the single authoritative check, unified `EXTENSION_ERROR_MESSAGE` punctuation, and removed the duplicate unindented block in `main()`.
- [x] **Remove unused `CLASS_ANY` enum** ([`lexer.c`](./lexer.c)): Replaced `dfa_step(state, CLASS_ANY)` with `' '`.
- [x] **Remove unreachable defensive branches:**
  - Removed `if (next < 0) next = STATE_IDENTIFIER;`
  - Removed `if (next < 0) next = STATE_INTEGER;`
  - Removed `if (accepted == NULL)` after digit scanning
  - Removed `if (state < 0) state = STATE_ERROR;`
- [x] **Fix false accepting state in DFA trace for keyword-prefix identifiers** ([`lexer.c`](./lexer.c)):
  - Transitioned `state` to `STATE_IDENTIFIER` (`q900`) when `accepted == NULL` before logging `ACCEPT`.
- [x] **Fix bare `\r` handling in string literals and character literals** ([`lexer.c`](./lexer.c)):
  - Stopped scanning on `source[pos] == '\r'` as well as `'\n'` so `SALITA_LITERAL` and `LETRA_LITERAL` cannot contain bare carriage returns (matching PDF p. 25).
- [x] **Fix comment `\r` tracing mismatch** ([`lexer.c`](./lexer.c)):
  - Stopped the comment loop on `'\r'` as well as `'\n'` and removed the post-loop `\r` strip.
- [x] **Align character-literal DFA and UTF-8 error-recovery column tracking** ([`lexer.c`](./lexer.c)):
  - Added `STATE_CHAR_READ` (`q909`, matching `q11` in PDF Figure 4 and [`dfa_delimiters_brackets.dot`](./dfa_delimiters_brackets.dot)) and drove `dfa_step()` consistently.
  - Handled 2-byte UTF-8 `ñ`/`Ñ` inside the multi-character error recovery loop so `column` does not drift.
- [x] **Fix OOM & `fclose` resource/error bugs:**
  - Changed `token_list_append()` to return `int` (`0` on `realloc` failure) and handled allocation failure via `record_token()` / `dfa_report_error()`.
  - Called `free(*source); *source = NULL; *length = 0;` on `fclose(file) != 0` in `lexer_read_source()`.
- [x] **Fix UTF-8 column padding in `dfa_write_symbol_span()`** ([`lexer.c`](./lexer.c)):
  - Counted multi-byte `ñ`/`Ñ` as 1 display column instead of 2 bytes so `Symbol Table` rows stay aligned.
- [x] **Refactor `g_token_collector` global side-channel** ([`lexer.c`](./lexer.c)):
  - Passed `TokenList *` explicitly to `lexer_scan()`, `dfa_report_error()`, and `emit_token_record()` instead of mutating a file-global pointer.
- [x] **Evaluate `dfa_token_kind_name()` naming consistency** ([`lexer.c`](./lexer.c)):
  - **Evaluated & kept as-is:** Retained current strings (`TOKEN_RES_bawas`..`TOKEN_RES_meron`, `"INVALID"`, `"LINE_COMMENT"`) for backward compatibility with [`README.txt`](./README.txt), [`CODE_GUIDE.md`](./CODE_GUIDE.md), and external grading scripts.

### Phase 4: Verification Plan (After Applying Part 2)

1. **Zero-warning compilation:**
   ```powershell
   gcc -std=c11 -Wall -Wextra -pedantic lexer.c -o lexer.exe
   gcc -std=c11 -Wall -Wextra -pedantic parser.c -o parser.exe
   ```
2. **Existing test programs:**
   - `.\run.bat .\program.rice` (expect exit `0`, valid `Symbol Table` and syntax check).
   - `.\lexer.exe .\program_error_handling.rice` (expect exit `1`, exact error lines `3` and `6`).
   - `.\lexer.exe .\program_invalid.rice` (expect exit `1`, exact error lines `4`, `7`, `8`).
   - All 7 files in [`guideline_tests/`](./guideline_tests/) (`.\parser.exe ".\Symbol Table" --no-prompt`, expecting exit `0` on the 6 valid tests and exit `1` on `error_recovery.rice`).
3. **Targeted regression tests:**
   - `2 ^ -3` parses cleanly; `a = 1.` after `BAYAD { ... }` fails with unexpected trailing tokens.
   - Keyword-prefix identifier `BU` logs `State: q900` (`TOKEN_IDENTIFIER`), not `q13`.
   - Single-quoted `'A'` and `'ñ'` succeed; `'ññ'` reports exact column without drift; bare `\r` inside `"..."` is rejected.

---

## PART 3: DEFERRED BACKLOG (Explicitly Ignored for Now)

### 3.1 Deferred [`parser.c`](./parser.c) Section 4C Cleanup (Come Back Later)

- **`parse_null_stmt()` (`WALA.`, `MALI.`, `TAMA.`)** ([`parser.c`](./parser.c#L576-L588), [`L616-L617`](./parser.c#L616-L617)): Decide whether standalone literal statements are valid JAVArice syntax or a hack for `MALI.` in `program.rice`; remove `WALA`/`MALI`/`TAMA` from `is_statement_start()` ([`parser.c`](./parser.c#L193-L194)) so `synchronize()` does not halt inside broken expressions.
- **Broken panic-mode suppression in `advance()`** ([`parser.c`](./parser.c#L106)): `p->panic_mode = 0` is cleared on every single token consumed rather than only in `synchronize()`.
- **`stop_requested` unwinding edge case** ([`parser.c`](./parser.c#L83-L85)): Typing `q` at the error prompt fakes `EOF` in `current()`, which can still trigger extra errors/re-prompts while unwinding if `synchronize()` resets `panic_mode`.
- **Interactive `prompt_on_error = 1` default** ([`parser.c`](./parser.c#L942)): Blocks `stdin` on syntax errors, including when called from [`run.bat`](./run.bat#L36) (which omits `--no-prompt`).
- **Misleading/copy-pasted comments in [`parser.c`](./parser.c):** Line 7 (*"Approach 1: Directly includes lexer.c..."*), lines 240–264 (`[ <noise> ]` inside phase rules), line 364 (non-existent `<output_stmt>`), lines 461–463 (duplicated `[ <default_clause> ] "}"`).
- **Fragile enum range loop in `token_kind_from_name()`** ([`parser.c`](./parser.c#L796-L805)): Iterates `TOKEN_KIND_ACCESSOR`..`TOKEN_KIND_EOF` numerically.

### 3.2 Future Compiler Phases (Out of Current Lexer + Parser Scope)

- Abstract Syntax Tree (AST) construction (`a KATUMBAS b` vs. `a == b` equivalence).
- Variable symbol table & declaration-before-use enforcement.
- Static/strict type checker (no implicit coercion, `WALA` operator limits, `PILI`/`KASO` type matching, no chained relationals).
- Built-in method arity and argument-type validation for `ULAM` and `RESIBO`.
- Transaction phase enforcement (`ORDER` vs. `LUTO` vs. `HAIN` vs. `BAYAD`) and loop-scope checking for `HINTO`/`TULOY`.
- Interpreter / runtime implementation of `ULAM`, `RESIBO`, fixed-point `NUMERO`, `/` vs. `\` division, short-circuit `&&`/`||`, `BASA`, and ASCII receipt formatting (`RESIBO:ilimbag`).
