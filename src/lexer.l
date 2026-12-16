%{
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <memory>
#include <ostream>
#include "ast.hpp"
#include "parser.hpp"

static int current_column = 1; 
static int paren_depth = 0;   

static int utf8CharCount(const char* s, int len) {
    int count = 0;
    for (int i = 0; i < len; ++i) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        if ((c & 0xC0) != 0x80) {
            ++count;
        }
    }
    return count;
}

static char* unescapeStringLiteral(const char* text, int len) {
    std::string out;
    out.reserve(len > 2 ? static_cast<size_t>(len - 2) : 0);
    for (int i = 1; i < len - 1; ++i) {
        if (text[i] == '\\' && i + 1 < len - 1) {
            char next = text[++i];
            switch (next) {
                case 'n':  out.push_back('\n'); break;
                case 't':  out.push_back('\t'); break;
                case 'r':  out.push_back('\r'); break;
                case '\\': out.push_back('\\'); break;
                case '"':  out.push_back('"');  break;
                default:   out.push_back(next); break;
            }
        } else {
            out.push_back(text[i]);
        }
    }
    return strdup(out.c_str());
}

#define YY_USER_ACTION \
    { \
        int cols = utf8CharCount(yytext, yyleng); \
        yylloc.first_line = yylineno; \
        yylloc.first_column = current_column; \
        yylloc.last_line = yylineno; \
        yylloc.last_column = current_column + (cols > 0 ? cols - 1 : 0); \
        current_column += cols; \
    }
%}

%option noyywrap
%option yylineno
%option nounput
%option noinput

%x BLOCK_COMMENT

/* ============================================================================
   幾何圖形識別字定義（無英文變數／函式命名）
   支援：● ○ ▲ △ ▼ ▽ ■ □ ◆ ◇ ★ ☆ ◈ ◉ ◎ ◐ ◑
   可接下標數字 ₀–₉（U+2080..2089）、ASCII 數字 0–9 或組合形狀（如 ●₁、○2、▲△）
   注意：▶ (U+25B6)、▷ (U+25B7) 為保留符號，不列入識別字
   ============================================================================ */
GEO_SHAPE   (\xe2\x97\x8f|\xe2\x97\x8b|\xe2\x96\xb2|\xe2\x96\xb3|\xe2\x96\xbc|\xe2\x96\xbd|\xe2\x96\xa0|\xe2\x96\xa1|\xe2\x97\x86|\xe2\x97\x87|\xe2\x98\x85|\xe2\x98\x86|\xe2\x97\x88|\xe2\x97\x89|\xe2\x97\x8e|\xe2\x97\x90|\xe2\x97\x91)
SUBSCRIPT   (\xe2\x82[\x80-\x89])

/* 完整 UTF-8 字元（供未知字元報錯使用，避免切碎多 byte 字元） */
UTF8_CHAR   ([\x00-\x7f]|[\xc2-\xdf][\x80-\xbf]|[\xe0-\xef][\x80-\xbf]{2}|[\xf0-\xf4][\x80-\xbf]{3})

%%

    /* 空白與註解 */
[ \t\r]+            { /* 略過水平空白 */ }
"//".*              { /* 略過單行註解 */ }

"/*"                { BEGIN(BLOCK_COMMENT); }
<BLOCK_COMMENT>"*/" { BEGIN(INITIAL); }
<BLOCK_COMMENT>\n   { current_column = 1; }
<BLOCK_COMMENT>.    { /* 略過多行註解內容 */ }
<BLOCK_COMMENT><<EOF>> {
                        fprintf(stderr, "%d:%d: error: unterminated block comment\n",
                                yylineno, current_column);
                        BEGIN(INITIAL);
                        return UNRECOGNIZED_CHAR;
                    }

    /* 多行 if/else 換行抑制：當下一行以 ✕ (else) 開頭時不產生敘述分隔 NEWLINE，
       讓 idea.docx 風格的多行寫法（⇒ ... \n ✕ ...）在 LALR(1) 下達成 0 衝突 */
\n/[ \t\r]*\xe2\x9c\x95 {
                        current_column = 1;
                    }

    /* 免分號設計：括號 () / [] 外才回傳 NEWLINE 作為敘述分隔符 */
\n                  {
                        current_column = 1;
                        if (paren_depth == 0) {
                            return NEWLINE;
                        }
                    }

    /* ========================================================================
       1. 函式、主程式進入點與結束記號
       ======================================================================== */
"\xc6\x92"          { return FN; }            /* ƒ (U+0192) 函式定義 */
"\xe2\x96\xb6"      { return MAIN_ENTRY; }    /* ▶ (U+25B6) 主程式進入點 (main) */
"\xe2\x88\x8e"      { return QED; }           /* ∎ (U+220E) 程式結束 (Q.E.D.) */

    /* ========================================================================
       2. 宣告、賦值、交換與資料流向
       ======================================================================== */
"\xe2\x89\x94"      { return DEF_OP; }        /* ≔ (U+2254) 變數宣告 */
"\xe2\x89\xa1"      { return CONST_OP; }      /* ≡ (U+2261) 常數宣告 */
"+\xe2\x86\x90"     { return PLUS_ASSIGN; }   /* +← 複合加賦值 / 集合加入 */
"-\xe2\x86\x90"     { return MINUS_ASSIGN; }  /* -← 複合減賦值 / 集合移除 */
"\xc3\x97\xe2\x86\x90" { return MUL_ASSIGN; } /* ×← 複合乘賦值 */
"\xc3\xb7\xe2\x86\x90" { return DIV_ASSIGN; } /* ÷← 複合除賦值 */
"\xe2\x86\x90"      { return ASSIGN_ARROW; }  /* ← (U+2190) 賦值 */
"\xe2\x87\x84"      { return SWAP_ARROW; }    /* ⇄ (U+21C4) 雙向交換 */
"\xe2\x86\x92"      { return RETURN_ARROW; }  /* → (U+2192) 回傳 / 回傳型別 */
"\xe2\x9e\x94"      { return RETURN_ARROW; }  /* ➔ (U+2794) 回傳（別名） */
"\xe2\x87\x92"      { return IMPLIES; }       /* ⇒ (U+21D2) 推導 / 條件成立分支 */
"\xe2\x96\xb7"      { return PIPE; }          /* ▷ (U+25B7) 管線串接 */

    /* ========================================================================
       3. 流程控制（判斷與迴圈）
       ======================================================================== */
"?"                 { return QUESTION; }      /* ?  (U+003F) 條件判斷 */
"\xe2\x9c\x95"      { return ELSE; }          /* ✕  (U+2715) 條件不成立分支 */
"\xe2\x86\xbb"      { return WHILE; }         /* ↻  (U+21BB) 條件迴圈 while */
"\xe2\x88\x80"      { return FOR; }           /* ∀  (U+2200) 範圍／集合迴圈 for */
"\xe2\x87\xa5"      { return BREAK; }         /* ⇥  (U+21E5) 跳出迴圈 break */
"\xe2\x86\xa9"      { return CONTINUE; }      /* ↩  (U+21A9) 繼續下一輪 continue */

    /* ========================================================================
       4. 數學、比較、邏輯與集合運算子
       ======================================================================== */
"\xc3\x97"          { return STAR; }          /* × (U+00D7) 乘 */
"\xc3\xb7"          { return SLASH; }         /* ÷ (U+00F7) 除 */
"\xe2\x89\xa0"      { return NEQ; }           /* ≠ (U+2260) 不等於 */
"\xe2\x89\xa4"      { return LE; }            /* ≤ (U+2264) 小於等於 */
"\xe2\x89\xa5"      { return GE; }            /* ≥ (U+2265) 大於等於 */
"\xe2\x88\xa7"      { return AND; }           /* ∧ (U+2227) 邏輯且 AND */
"\xe2\x88\xa8"      { return OR; }            /* ∨ (U+2228) 邏輯或 OR */
"\xc2\xac"          { return NOT; }           /* ¬ (U+00AC) 邏輯非 NOT */
"\xe2\x8a\xa4"      { return TRUE_LIT; }      /* ⊤ (U+22A4) 真 */
"\xe2\x8a\xa5"      { return FALSE_LIT; }     /* ⊥ (U+22A5) 偽 */
"\xe2\x88\x88"      { return IN; }            /* ∈ (U+2208) 屬於 */
"\xe2\x88\x89"      { return NOT_IN; }        /* ∉ (U+2209) 不屬於 */
"\xe2\x88\x85"      { return EMPTY_SET; }     /* ∅ (U+2205) 空集合 */

    /* ========================================================================
       5. 內建操作與型別符號
       ======================================================================== */
"\xe2\x9c\x8e"      { return PRINT; }         /* ✎ (U+270E) 螢幕輸出 */
"#"                 { return BUILTIN_LEN; }   /* #  元素數量 len */
"\xe2\x88\x91"      { return BUILTIN_SUM; }   /* ∑  (U+2211) 總和 sum */
"\xce\xbc"          { return BUILTIN_AVG; }   /* μ  (U+03BC) 平均 avg */
"\xe2\x84\xa4"      { return TYPE_INT; }      /* ℤ  (U+2124) 整數型別 */
"\xe2\x84\xac"      { return TYPE_BOOL; }     /* ℬ  (U+212C) 布林型別 */

    /* ========================================================================
       6. 標點、範圍與基本算術符號
       ======================================================================== */
"..="               { return DOTDOTEQ; }
".."                { return DOTDOT; }
"="                 { return EQ; }
"<"                 { return LT; }
">"                 { return GT; }
"+"                 { return PLUS; }
"-"                 { return MINUS; }
"%"                 { return PERCENT; }
"("                 { ++paren_depth; return LPAREN; }
")"                 { if (paren_depth > 0) --paren_depth; return RPAREN; }
"["                 { ++paren_depth; return LBRACKET; }
"]"                 { if (paren_depth > 0) --paren_depth; return RBRACKET; }
"{"                 { return LBRACE; }
"}"                 { return RBRACE; }
":"                 { return COLON; }
","                 { return COMMA; }
";"                 { return SEMICOLON; }

    /* ========================================================================
       7. 字面值與幾何符號識別字
       ======================================================================== */
\"([^\\\"\n]|\\.)*\" {
                        yylval.str_val = unescapeStringLiteral(yytext, yyleng);
                        return STRING_LITERAL;
                    }

[0-9]+              {
                        yylval.int_val = std::strtoll(yytext, nullptr, 10);
                        return INTEGER_LITERAL;
                    }

{GEO_SHAPE}({GEO_SHAPE}|[0-9]|{SUBSCRIPT})* {
                        yylval.str_val = strdup(yytext);
                        return IDENTIFIER;
                    }

    /* 英文單字與其他未定義符號一律視為詞法錯誤 */
[a-zA-Z_][a-zA-Z0-9_]* {
                        fprintf(stderr, "%d:%d: error: unrecognized English token '%s' (this language uses pure math/geometric symbols only)\n",
                                yylineno, yylloc.first_column, yytext);
                        return UNRECOGNIZED_CHAR;
                    }

{UTF8_CHAR}         {
                        fprintf(stderr, "%d:%d: error: unrecognized symbol '%s'\n",
                                yylineno, yylloc.first_column, yytext);
                        return UNRECOGNIZED_CHAR;
                    }

.                   {
                        fprintf(stderr, "%d:%d: error: unrecognized byte 0x%02x\n",
                                yylineno, yylloc.first_column, static_cast<unsigned char>(yytext[0]));
                        return UNRECOGNIZED_CHAR;
                    }

%%

void uplus_reset_lexer() {
    yylineno = 1;
    current_column = 1;
    paren_depth = 0;
    BEGIN(INITIAL);
}

static const char* tokenName(int t) {
#define TV_TOKEN(n) case n: return #n;
    switch (t) {
        TV_TOKEN(FN) TV_TOKEN(MAIN_ENTRY) TV_TOKEN(QED)
        TV_TOKEN(DEF_OP) TV_TOKEN(CONST_OP)
        TV_TOKEN(PLUS_ASSIGN) TV_TOKEN(MINUS_ASSIGN) TV_TOKEN(MUL_ASSIGN) TV_TOKEN(DIV_ASSIGN)
        TV_TOKEN(ASSIGN_ARROW) TV_TOKEN(SWAP_ARROW) TV_TOKEN(RETURN_ARROW)
        TV_TOKEN(IMPLIES) TV_TOKEN(PIPE)
        TV_TOKEN(QUESTION) TV_TOKEN(ELSE) TV_TOKEN(WHILE)
        TV_TOKEN(FOR) TV_TOKEN(BREAK) TV_TOKEN(CONTINUE)
        TV_TOKEN(IN) TV_TOKEN(NOT_IN) TV_TOKEN(EMPTY_SET)
        TV_TOKEN(AND) TV_TOKEN(OR) TV_TOKEN(NOT) TV_TOKEN(TRUE_LIT) TV_TOKEN(FALSE_LIT)
        TV_TOKEN(PRINT)
        TV_TOKEN(BUILTIN_LEN) TV_TOKEN(BUILTIN_SUM) TV_TOKEN(BUILTIN_AVG)
        TV_TOKEN(TYPE_INT) TV_TOKEN(TYPE_BOOL)
        TV_TOKEN(DOTDOTEQ) TV_TOKEN(DOTDOT)
        TV_TOKEN(EQ) TV_TOKEN(NEQ) TV_TOKEN(LE) TV_TOKEN(GE) TV_TOKEN(LT) TV_TOKEN(GT)
        TV_TOKEN(PLUS) TV_TOKEN(MINUS) TV_TOKEN(STAR) TV_TOKEN(SLASH) TV_TOKEN(PERCENT)
        TV_TOKEN(LPAREN) TV_TOKEN(RPAREN) TV_TOKEN(LBRACKET) TV_TOKEN(RBRACKET)
        TV_TOKEN(LBRACE) TV_TOKEN(RBRACE) TV_TOKEN(COLON) TV_TOKEN(COMMA)
        TV_TOKEN(SEMICOLON) TV_TOKEN(NEWLINE)
        TV_TOKEN(INTEGER_LITERAL) TV_TOKEN(IDENTIFIER) TV_TOKEN(STRING_LITERAL)
        TV_TOKEN(UNRECOGNIZED_CHAR)
        default: return "UNKNOWN";
    }
#undef TV_TOKEN
}

// 詞法階段展示：逐一輸出 token（行:欄、種類、原始字串），回傳 token 數量
int uplus_dump_tokens(FILE* fp, std::ostream& os) {
    uplus_reset_lexer();
    yyin = fp;
    int count = 0;
    int tok;
    os << "  LINE:COL  TOKEN              LEXEME\n";
    while ((tok = yylex()) != 0) {
        ++count;
        std::string lexeme = (tok == NEWLINE) ? "\\n" : std::string(yytext);
        std::string loc = std::to_string(yylloc.first_line - (tok == NEWLINE ? 1 : 0)) + ":" + std::to_string(yylloc.first_column);
        std::string name = tokenName(tok);
        if (std::string(name) == "UNKNOWN") name = "CHAR";
        os << "  " << loc << std::string(loc.size() < 10 ? 10 - loc.size() : 1, ' ')
           << name << std::string(name.size() < 19 ? 19 - name.size() : 1, ' ')
           << lexeme << "\n";
        if (tok == IDENTIFIER || tok == STRING_LITERAL) {
            free(yylval.str_val);
        }
    }
    yyrestart(fp);
    return count;
}
