JAVARICE C LEXICAL ANALYZER
===========================

This folder contains an independent C implementation of the JAVArice lexer
and recursive-descent parser. The lexer uses an explicit finite automaton,
starting at state q0, together with scanner lookahead for decimal points,
two-character operators, and two-byte UTF-8 ñ/Ñ sequences to recognize
lexemes and produce tokens.


CLONING THE REPOSITORY
----------------------

Install Git for your operating system, then open a terminal in the folder
where you want the project and run:

Windows: https://git-scm.com/download/win
macOS: Git is included with Apple's Command Line Tools; install them with
       xcode-select --install

    git clone https://github.com/Garmoe/Lexical-Analyzer.git
    cd Lexical-Analyzer

You can then open this folder in VS Code. If you already have the project
files, skip this section.


DEPENDENCIES AND INSTALLATION
-----------------------------

The project has no third-party library dependencies. It requires GCC to build
the program. GCC's C standard library comes with the compiler toolchain.

To install GCC on Windows:

1. Download and install MSYS2 from https://www.msys2.org/.
2. Open the MSYS2 UCRT64 terminal from the Start menu.
3. Install the GCC toolchain by running:

       pacman -S --needed mingw-w64-ucrt-x86_64-gcc

4. Add C:\msys64\ucrt64\bin to the Windows PATH if the installer used the
   default MSYS2 location. Restart VS Code or open a new terminal afterward.
5. Confirm that GCC is available:

       gcc --version

If MSYS2 was installed in a different folder, use that installation's
UCRT64\bin folder in PATH instead.

To install the C compiler on macOS:

1. Open Terminal.
2. Install Apple's Command Line Tools, which provide Clang, Git, and the
   standard C development tools:

       xcode-select --install

3. Follow the installer prompts, then confirm the compiler is available:

       clang --version


BUILDING AND RUNNING
--------------------

The entire lexical analyzer is implemented as a self-contained program in
lexer.c.

To compile with GCC, open a terminal in this folder and run:

    gcc -std=c11 -Wall -Wextra -pedantic lexer.c -o lexer.exe

To run the lexer on the sample program:

    .\lexer.exe .\program.rice

To run the error-handling example:

    .\lexer.exe .\program_error_handling.rice

To run the invalid-token demonstration:

    .\lexer.exe .\program_invalid.rice

To build the Recursive-Descent parser and run the full lexer-to-parser pipeline:

    gcc -std=c11 -Wall -Wextra -pedantic lexer.c -o lexer.exe
    gcc -std=c11 -Wall -Wextra -pedantic parser.c -o parser.exe
    .\run.bat .\program.rice

The launcher stops if lexing fails. To run the stages separately:

    .\lexer.exe .\program.rice
    .\parser.exe

The parser reads the machine-readable token stream embedded in the generated
"Symbol Table" report, writes an indented parse tree to "Parse-Tree" in
the current working directory, and appends a SYNTAX ANALYSIS RESULTS section
(status and any syntax ERROR diagnostics) after PARSER_TOKEN_STREAM_END in
that report (replacing any prior parser section on re-runs). To use a
different report, change the output file, or enable parser tracing:

    .\parser.exe ".\Symbol Table" --trace
    .\parser.exe ".\Symbol Table" --output .\Parse-Tree

After a syntax error, the parser prompts whether to continue recovery. Use
`--no-prompt` for non-interactive runs.

The sample program demonstrates `BASA(target[, prompt])` input,
`RESIBO:ilimbag(...)` output, the `HABANG`, `ULIT ... HABANG`, and `PARA`
loop forms, and `PILI`/`KASO`/`IBA` case selection.

See CODE_GUIDE.md, PARSER_CODE_GUIDE.md, and Implement-Roadmap.md for the
lexer architecture, parser grammar, token-stream format, current limitations,
and reconciliation roadmap.

On macOS, compile with Clang from Terminal in this folder:

    clang -std=c11 -Wall -Wextra -pedantic lexer.c -o lexer

Run the sample program:

    ./lexer ./program.rice

Run the error-handling example:

    ./lexer ./program_error_handling.rice

Run the invalid-token demonstration:

    ./lexer ./program_invalid.rice

To build and run the Recursive-Descent parser:

    ./lexer ./program.rice
    clang -std=c11 -Wall -Wextra -pedantic parser.c -o parser
    ./parser

The input file must have the .rice extension and contain supported
printable ASCII text, standard whitespace (spaces, tabs, carriage returns,
newlines), and the two-byte UTF-8 Filipino letters ñ and Ñ. The lexer creates
or replaces a file named "Symbol Table" (with no file extension) in the
current working directory.


FINITE AUTOMATON AND TOKENIZATION
---------------------------------

The DFA transitions are explicit in lexer.c. dfa_step switches on the current
state, then switches on the input character to select the next state. For
example, B moves to WORD_B, U moves to WORD_BU, and O moves to WORD_BUO.
For word tokens and standard symbols, reaching an accepting state determines
the token without completed-word string comparisons; ORDERX continues through
the identifier path and is emitted as an identifier rather than as ORDER
followed by another token. In addition, lexer_scan applies one-character
lookahead for decimal points (distinguishing 120.00 from 120.) and
two-character operators (such as == and &&), and handles two-byte UTF-8 ñ/Ñ
sequences directly when scanning identifiers, literals, and comments.

lexer.c maps the resulting token kind to its printed label and writes the
token-table and acceptance records.


SYMBOL TABLE OUTPUT
-------------------

The generated "Symbol Table" file starts with the token table, with two
columns:

    TOKEN TYPE               | LEXEME

Recognized comments appear as LINE_COMMENT rows. Lexical errors appear as
INVALID rows. Below the table, the output includes each scanned character,
the DFA state transitions, and PASS, ACCEPT, or REJECT records. PASS rows
show intermediate accepting states for multi-character lexemes, while ACCEPT
records show the final state, token, and category, making it visible why a
word is recognized as a keyword, reserved word, or identifier.

At the end of the lexer report, the lexer writes a machine-readable token stream
between PARSER_TOKEN_STREAM_BEGIN and PARSER_TOKEN_STREAM_END. Each record
contains the token name, source line, source column, and hexadecimal lexeme.
The parser reads this section (it does not rescan the .rice source file) and
appends a SYNTAX ANALYSIS RESULTS section after PARSER_TOKEN_STREAM_END with
the syntax status and any ERROR diagnostics.


LEXEME AND TOKEN TABLES
-----------------------

The counts below match the transitions and accepting states in lexer.c:
19 keywords, 39 reserved words (including the keywords), 11 noise words,
17 operation symbols, 4 brackets, 3 punctuation/accessor delimiters (., ,, :),
and 2 literal boundary delimiters (", ').

KEYWORDS (19)
Lexeme       Token
------------ ----------------------
LETRA        TOKEN_KW_LETRA
SALITA       TOKEN_KW_SALITA
BUO          TOKEN_KW_BUO
BASA         TOKEN_KW_BASA
NUMERO       TOKEN_KW_NUMERO
KUNDISYON    TOKEN_KW_KUNDISYON
KUNG         TOKEN_KW_KUNG
KUNDI        TOKEN_KW_KUNDI
PILI         TOKEN_KW_PILI
KASO         TOKEN_KW_KASO
IBA          TOKEN_KW_IBA
HABANG       TOKEN_KW_HABANG
HANGGANG     TOKEN_KW_HANGGANG
HAKBANG      TOKEN_KW_HAKBANG
PARA         TOKEN_KW_PARA
ULIT         TOKEN_KW_ULIT
HINTO        TOKEN_KW_HINTO
TULOY        TOKEN_KW_TULOY
WALA         TOKEN_KW_WALA

RESERVED WORDS (19 KEYWORDS + 20 = 39)
Lexeme       Token
------------ ----------------------
TAMA         TOKEN_RES_TAMA
MALI         TOKEN_RES_MALI
KATUMBAS     TOKEN_RES_KATUMBAS
ULAM         TOKEN_RES_ULAM
RESIBO       TOKEN_RES_RESIBO
ilagay       TOKEN_RES_ilagay
meron        TOKEN_RES_meron
kumuha       TOKEN_RES_kumuha
dagdag       TOKEN_RES_dagdag
bawas        TOKEN_RES_bawas
kalkula      TOKEN_RES_kalkula
diskwento    TOKEN_RES_diskwento
bayaran      TOKEN_RES_bayaran
ilimbag      TOKEN_RES_ilimbag
linisin      TOKEN_RES_linisin
hatian       TOKEN_RES_hatian
ORDER        TOKEN_RES_ORDER
LUTO         TOKEN_RES_LUTO
HAIN         TOKEN_RES_HAIN
BAYAD        TOKEN_RES_BAYAD

NOISE WORDS (11)
Lexeme       Token
------------ ----------------------
po           TOKEN_NOISE_WORD
na           TOKEN_NOISE_WORD
lang         TOKEN_NOISE_WORD
at           TOKEN_NOISE_WORD
nang         TOKEN_NOISE_WORD
ng           TOKEN_NOISE_WORD
ngani        TOKEN_NOISE_WORD
ang          TOKEN_NOISE_WORD
ay           TOKEN_NOISE_WORD
nito         TOKEN_NOISE_WORD
opo          TOKEN_NOISE_WORD

OPERATION SYMBOLS (17)
Lexeme       Token
------------ ----------------------
+            TOKEN_OP_ADD
-            TOKEN_OP_SUB
*            TOKEN_OP_MUL
/            TOKEN_OP_DIV
%            TOKEN_OP_MOD
\            TOKEN_OP_INTDIV
^            TOKEN_OP_POW
=            TOKEN_ASSIGNMENT
==           TOKEN_REL_EQ
!=           TOKEN_REL_NEQ
>            TOKEN_REL_GT
>=           TOKEN_REL_GTE
<            TOKEN_REL_LT
<=           TOKEN_REL_LTE
!            TOKEN_LOGIC_NOT
&&           TOKEN_LOGIC_AND
||           TOKEN_LOGIC_OR

BRACKETS (4) AND DELIMITERS (5)
Lexeme       Token
------------ ----------------------
(            TOKEN_LPAREN
)            TOKEN_RPAREN
{            TOKEN_LBRACE
}            TOKEN_RBRACE

The colon (:) is recognized as TOKEN_ACCESSOR.
The punctuation symbols . and , are recognized as tokens (TOKEN_TERMINATOR and TOKEN_SEPARATOR).
Double quotes (") and single quotes (') delimit SALITA string literals and LETRA character literals.



OTHER LEXICAL ELEMENTS
----------------------

Identifiers:
    Start with an ASCII letter (A-Z, a-z) or Filipino letter (Ñ, ñ);
    subsequent characters may include letters (A-Z, a-z, Ñ, ñ), digits
    (0-9), and underscores (_). Identifiers cannot begin with a digit or
    underscore.

Numeric literals:
    Integers and decimal numbers with digits on both sides of the decimal
    point.

String literals:
    Double-quoted text on one source line (supports UTF-8 ñ/Ñ).

Character literals:
    Single-quoted single character on one source line (supports UTF-8 ñ/Ñ).
    Empty (''), multi-character, and unterminated character literals are
    reported as lexical errors.

Comments:
    Begin with @ and continue to the end of the line.

Whitespace:
    Spaces, tabs, and line endings (used to track line/column coordinates
    and discarded before parser token emission).

Unsupported control characters and non-ASCII bytes other than UTF-8 ñ/Ñ are
rejected during file reading. Unknown symbols, identifiers starting with a
digit or underscore, lone & or |, invalid/unterminated character literals,
and unterminated strings are reported as lexical errors (INVALID). The lexer
writes the symbol-table file when lexical errors are found and exits with a
failure status.
