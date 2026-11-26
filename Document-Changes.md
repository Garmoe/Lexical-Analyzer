# JAVArice Document (Proposal) Updates

## PART 1: PDF SPECIFICATION CHANGES (Document-Only Edits)

*All items below target the source document for the 29-page JAVArice PDF. No C source files are modified by Part 1. Sections 1.1–1.4 reflect the completed 26-page → 29-page edits; Section 1.5 tracks the remaining and newly discovered items.*

### 1.5 Remaining & New PDF Fixes (29-Page Audit)

- [ ] **High — Fix `NUMERO_LIT` EBNF rule (PDF p. 27, §6):**
  - Currently states `NUMERO_LIT → <digit> <digit> { <digit> } "." <digit> <digit> { <digit> }`, requiring **≥ 2 digits** before and after `.` (which also contradicts the PDF's own `0.20`, `5.00`, `3.5`, and `0.00` examples on pp. 20 & 22).
  - Update to `NUMERO_LIT → <digit> { <digit> } "." <digit> { <digit> }` to match [`lexer.c`](./lexer.c#L1842-L1861).
- [ ] **High — Remove contradictory `ORDER` restriction claim (PDF p. 9, §4b):**
  - Remove/soften *"where the parser strictly expects variable assignments and RESIBO:dagdag commands"* in the `ORDER` table row; this contradicts PDF pp. 3 & 24 (*Implementation Scope*), [`parser.c`](./parser.c#L241-L246) (which accepts any `<statement>` in `ORDER`), and [`program.rice`](./program.rice#L17-L28).
- [ ] **High — Remove §8c Hard & Soft Returns internal contradiction (PDF p. 17):**
  - Delete the stale leftover Paragraph 1 (*"Hard returns or newlines are processed as whitespace tokens by the lexical analyzer..."*), leaving only Paragraph 2 (*"discarded by the lexer without emitting a BLANK token"*), which matches [`lexer.c`](./lexer.c#L1726-L1734).
- [ ] **Medium — Clarify 255-byte `Token.lexeme` cap applies to all tokens (PDF pp. 4, 16):**
  - Currently disclosed only for identifiers (§2, p. 4) and line comments (§6, p. 16). Clarify that [`Token.lexeme[256]`](./lexer.c#L92) caps **every** token in `PARSER_TOKEN_STREAM` (including `SALITA` strings, numeric literals, and `INVALID` error messages) and that byte truncation can split a 2-byte UTF-8 `ñ`/`Ñ` mid-character.
- [ ] **Medium — Clarify character-set & literal-boundary edge behavior (PDF pp. 3, 21, 27):**
  - Note that raw tab (`\t`, ASCII 9) is currently accepted inside `SALITA` strings, `LETRA` char literals, and `@` comments in [`lexer.c`](./lexer.c#L1371-L1383).
  - Note that [`lexer_read_source()`](./lexer.c#L1665-L1691) enforces printable ASCII + standard whitespace + UTF-8 `ñ`/`Ñ` across the entire file, rejecting other non-ASCII UTF-8 bytes even inside `@` comments and `SALITA` strings.
- [ ] **Medium — Document or decide on undocumented implemented syntax & tooling behaviors (PDF pp. 3, 22, 26–28):**
  - **Decide on `<null_stmt>` (`WALA.`, `MALI.`, `TAMA.`):** Implemented in [`parser.c`](./parser.c#L576-L588) ([`L616-L617`](./parser.c#L616-L617)) and used in [`program.rice`](./program.rice#L25), with zero mention in the PDF. Either document it in PDF §12 & §4 EBNF or remove it later.
  - **Expand Tooling Pipeline details (optional, p. 3 or appendix):** Cover [`run.bat`](./run.bat), `parser.exe` CLI flags (`[symbol-table-file]`, `--trace`/`-t`, `--no-prompt`), panic-mode recovery & default interactive `stdin` prompt, case-sensitive lowercase `.rice` & regular-file (`S_ISREG`) validation (overwriting `Symbol Table` on read failure), `PASS`/`ACCEPT`/`REJECT`/`SCAN`/`DFA` trace format, hex-encoded `PARSER_TOKEN_STREAM` (`TOKEN_KIND|line|column|HEX`), abort-on-first-`TOKEN_KIND_INVALID`, and single-lexeme grouping for invalid identifiers (`_foo`, `123user`, `12.34abc`).
  - **Optional parser edge forms:** Note that `<power> → <primary> [ "^" <unary> ]` also parses `2 ^ !x`, and `<literal>` in `KASO <literal>:` also permits `KASO WALA:`.
- [ ] **Low — Fix PDF typos, formatting & diagram label notes (PDF pp. 8, 11–14, 21, 22):**
  - **p. 8 (`bawas` row):** Remove literal markdown backticks around `` `bawas` ``.
  - **p. 14 (§5 Noise Words):** Close the missing parenthesis in `(e.g., ORDER po, where po...`.
  - **p. 21 (§11 table):** Move the *Implementation Scope* note out of the `SALITA` description cell to below the table.
  - **p. 22 (§12c prose):** Mention `KUNDI KUNG` (else-if chaining) alongside single/two-way `KUNG` / `KUNDI` (already in p. 26 EBNF and [`parser.c`](./parser.c#L452)).
  - **pp. 11–14 (Figs. 2.1–2.4):** Note that diagram state labels use uppercase `KW_*`/`RW_*` conventions whereas [`lexer.c`](./lexer.c#L1390-L1463) emits `TOKEN_KW_*`, `TOKEN_RES_*` with lowercase method names (`TOKEN_RES_ilagay`–`TOKEN_RES_hatian`), `INVALID`, and `LINE_COMMENT`.
