# JAVArice Document (Proposal) Updates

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