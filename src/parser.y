%{
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#include <memory>
#include "ast.hpp"
#include "diagnostic.hpp"

// Forward declarations
int yylex();
void yyerror(minifun::Program** out_program, minifun::DiagnosticEngine* diag, const char* s);

static minifun::BlockStmt* wrapAsBlock(minifun::Stmt* s) {
    if (auto* b = dynamic_cast<minifun::BlockStmt*>(s)) {
        return b;
    }
    std::vector<std::unique_ptr<minifun::Stmt>> stmts;
    minifun::SourceLocation loc = s ? s->location() : minifun::SourceLocation();
    if (s) {
        stmts.emplace_back(s);
    }
    return new minifun::BlockStmt(std::move(stmts), loc);
}

static minifun::FunctionDecl* makeScriptMain(std::vector<minifun::Stmt*>* stmtList,
                                             const minifun::SourceLocation& loc) {
    std::vector<std::unique_ptr<minifun::Stmt>> stmts;
    if (stmtList) {
        for (auto* s : *stmtList) {
            stmts.emplace_back(s);
        }
        delete stmtList;
    }
    auto block = std::make_unique<minifun::BlockStmt>(std::move(stmts), loc);
    return new minifun::FunctionDecl("main", {}, "Int", std::move(block), loc);
}
%}

%locations
%define parse.error verbose
%parse-param { minifun::Program** out_program }
%parse-param { minifun::DiagnosticEngine* diag }

%code requires {
    #include <cstdint>
    #include <vector>
    #include "ast.hpp"
    #include "diagnostic.hpp"
}

%union {
    int64_t int_val;
    char* str_val;
    minifun::Expr* expr;
    minifun::Stmt* stmt;
    minifun::BlockStmt* block;
    minifun::SwapTarget* swap_target;
    minifun::FunctionDecl* func;
    minifun::Program* program;
    std::vector<minifun::Param>* param_list;
    std::vector<minifun::Expr*>* expr_list;
    std::vector<minifun::Stmt*>* stmt_list;
}

%token FN "ƒ"
%token MAIN_ENTRY "▶"
%token QED "∎"
%token DEF_OP "≔"
%token CONST_OP "≡"
%token PLUS_ASSIGN "+←"
%token MINUS_ASSIGN "-←"
%token MUL_ASSIGN "×←"
%token DIV_ASSIGN "÷←"
%token ASSIGN_ARROW "←"
%token SWAP_ARROW "⇄"
%token RETURN_ARROW "→"
%token IMPLIES "⇒"
%token PIPE "▷"
%token QUESTION "?"
%token ELSE "✕"
%token WHILE "↻"
%token FOR "∀"
%token BREAK "⇥"
%token CONTINUE "↩"
%token IN "∈"
%token NOT_IN "∉"
%token EMPTY_SET "∅"
%token AND "∧"
%token OR "∨"
%token NOT "¬"
%token TRUE_LIT "⊤"
%token FALSE_LIT "⊥"
%token PRINT "✎"
%token BUILTIN_LEN "#"
%token BUILTIN_SUM "∑"
%token BUILTIN_AVG "μ"
%token TYPE_INT "ℤ"
%token TYPE_BOOL "ℬ"
%token DOTDOTEQ "..="
%token DOTDOT ".."
%token EQ "=" NEQ "≠" LE "≤" GE "≥" LT "<" GT ">"
%token PLUS "+" MINUS "-" STAR "×" SLASH "÷" PERCENT "%"
%token LPAREN "(" RPAREN ")"
%token LBRACKET "[" RBRACKET "]"
%token LBRACE "{" RBRACE "}"
%token COLON ":" COMMA "," SEMICOLON ";"
%token NEWLINE "newline"
%token UNRECOGNIZED_CHAR "unrecognized symbol"

%token <int_val> INTEGER_LITERAL
%token <str_val> IDENTIFIER
%token <str_val> STRING_LITERAL

%type <program> program function_seq
%type <func> function
%type <param_list> opt_parameters parameters
%type <expr_list> opt_arguments arguments print_args dict_items
%type <expr> expression pipe_expr logical_or logical_and equality relational additive multiplicative unary primary print_arg
%type <stmt> statement simple_stmt compound_stmt if_stmt branch_body
%type <swap_target> swap_target
%type <block> block
%type <stmt_list> stmt_seq
%type <int_val> type_name opt_return_type opt_type_annot
%type <str_val> builtin_fn

%destructor {
    if ($$) {
        for (auto* expr : *$$) {
            delete expr;
        }
        delete $$;
    }
} <expr_list>

%destructor {
    if ($$) {
        for (auto* s : *$$) {
            delete s;
        }
        delete $$;
    }
} <stmt_list>

%start program

%%

sep
    : NEWLINE
    | SEMICOLON
    ;

sep_list
    : sep
    | sep_list sep
    ;

opt_seps
    : /* empty */
    | sep_list
    ;


program
    : opt_seps
      {
          $$ = new minifun::Program();
          *out_program = $$;
      }
    | opt_seps function_seq
      {
          $$ = $2;
          *out_program = $$;
      }
    | opt_seps function_seq sep_list
      {
          $$ = $2;
          *out_program = $$;
      }
    | opt_seps function_seq QED opt_seps
      {
          $$ = $2;
          *out_program = $$;
      }
    | opt_seps function_seq sep_list QED opt_seps
      {
          $$ = $2;
          *out_program = $$;
      }
    | opt_seps stmt_seq QED opt_seps
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::Program();
          $$->addFunction(std::unique_ptr<minifun::FunctionDecl>(makeScriptMain($2, loc)));
          *out_program = $$;
      }
    | opt_seps stmt_seq sep_list QED opt_seps
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::Program();
          $$->addFunction(std::unique_ptr<minifun::FunctionDecl>(makeScriptMain($2, loc)));
          *out_program = $$;
      }
    | opt_seps function_seq sep_list stmt_seq QED opt_seps
      {
          minifun::SourceLocation loc("", @4.first_line, @4.first_column);
          $2->addFunction(std::unique_ptr<minifun::FunctionDecl>(makeScriptMain($4, loc)));
          $$ = $2;
          *out_program = $$;
      }
    | opt_seps function_seq sep_list stmt_seq sep_list QED opt_seps
      {
          minifun::SourceLocation loc("", @4.first_line, @4.first_column);
          $2->addFunction(std::unique_ptr<minifun::FunctionDecl>(makeScriptMain($4, loc)));
          $$ = $2;
          *out_program = $$;
      }
    ;

function_seq
    : function
      {
          $$ = new minifun::Program();
          $$->addFunction(std::unique_ptr<minifun::FunctionDecl>($1));
      }
    | function_seq sep_list function
      {
          $1->addFunction(std::unique_ptr<minifun::FunctionDecl>($3));
          $$ = $1;
      }
    ;

type_name
    : TYPE_INT  { $$ = 0; }
    | TYPE_BOOL { $$ = 1; }
    ;

opt_return_type
    : /* empty */
      { $$ = 0; }
    | RETURN_ARROW type_name
      { $$ = $2; }
    ;

function
    : FN IDENTIFIER LPAREN opt_parameters RPAREN opt_return_type IMPLIES expression
      {
          std::vector<minifun::Param> params;
          if ($4) {
              params = std::move(*$4);
              delete $4;
          }
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::FunctionDecl(
              $2,
              std::move(params),
              $6 == 1 ? "Bool" : "Int",
              std::unique_ptr<minifun::Expr>($8),
              loc
          );
          free($2);
      }
    | FN IDENTIFIER LPAREN opt_parameters RPAREN opt_return_type block
      {
          std::vector<minifun::Param> params;
          if ($4) {
              params = std::move(*$4);
              delete $4;
          }
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::FunctionDecl(
              $2,
              std::move(params),
              $6 == 1 ? "Bool" : "Int",
              std::unique_ptr<minifun::BlockStmt>($7),
              loc
          );
          free($2);
      }
    | MAIN_ENTRY opt_return_type block
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::FunctionDecl(
              "main",
              {},
              $2 == 1 ? "Bool" : "Int",
              std::unique_ptr<minifun::BlockStmt>($3),
              loc
          );
      }
    | MAIN_ENTRY LPAREN opt_parameters RPAREN opt_return_type block
      {
          std::vector<minifun::Param> params;
          if ($3) {
              params = std::move(*$3);
              delete $3;
          }
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::FunctionDecl(
              "main",
              std::move(params),
              $5 == 1 ? "Bool" : "Int",
              std::unique_ptr<minifun::BlockStmt>($6),
              loc
          );
      }
    ;

opt_parameters
    : /* empty */
      {
          $$ = new std::vector<minifun::Param>();
      }
    | parameters
      {
          $$ = $1;
      }
    ;

parameters
    : IDENTIFIER
      {
          $$ = new std::vector<minifun::Param>();
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$->emplace_back($1, "Int", loc);
          free($1);
      }
    | IDENTIFIER COLON type_name
      {
          $$ = new std::vector<minifun::Param>();
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$->emplace_back($1, $3 == 1 ? "Bool" : "Int", loc);
          free($1);
      }
    | parameters COMMA IDENTIFIER
      {
          minifun::SourceLocation loc("", @3.first_line, @3.first_column);
          $1->emplace_back($3, "Int", loc);
          free($3);
          $$ = $1;
      }
    | parameters COMMA IDENTIFIER COLON type_name
      {
          minifun::SourceLocation loc("", @3.first_line, @3.first_column);
          $1->emplace_back($3, $5 == 1 ? "Bool" : "Int", loc);
          free($3);
          $$ = $1;
      }
    ;

block
    : LBRACE opt_seps RBRACE
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::BlockStmt({}, loc);
      }
    | LBRACE opt_seps stmt_seq RBRACE
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          std::vector<std::unique_ptr<minifun::Stmt>> stmts;
          for (auto* s : *$3) {
              stmts.emplace_back(s);
          }
          delete $3;
          $$ = new minifun::BlockStmt(std::move(stmts), loc);
      }
    | LBRACE opt_seps stmt_seq sep_list RBRACE
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          std::vector<std::unique_ptr<minifun::Stmt>> stmts;
          for (auto* s : *$3) {
              stmts.emplace_back(s);
          }
          delete $3;
          $$ = new minifun::BlockStmt(std::move(stmts), loc);
      }
    ;

stmt_seq
    : statement
      {
          $$ = new std::vector<minifun::Stmt*>();
          $$->push_back($1);
      }
    | stmt_seq sep_list statement
      {
          $1->push_back($3);
          $$ = $1;
      }
    ;

opt_type_annot
    : /* empty */
      { $$ = 0; }
    | COLON type_name
      { $$ = $2; }
    ;

statement
    : simple_stmt
      { $$ = $1; }
    | compound_stmt
      { $$ = $1; }
    ;

simple_stmt
    : IDENTIFIER opt_type_annot DEF_OP expression
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::VarDeclStmt(
              $1,
              $2 == 1 ? "Bool" : "Int",
              std::unique_ptr<minifun::Expr>($4),
              /*isConst=*/false,
              loc
          );
          free($1);
      }
    | IDENTIFIER opt_type_annot DEF_OP LBRACKET RBRACKET
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::ArrayDeclStmt($1, {}, loc);
          free($1);
      }
    | IDENTIFIER opt_type_annot DEF_OP LBRACKET arguments RBRACKET
      {
          std::vector<std::unique_ptr<minifun::Expr>> elems;
          if ($5) {
              for (auto* e : *$5) {
                  elems.emplace_back(e);
              }
              delete $5;
          }
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::ArrayDeclStmt($1, std::move(elems), loc);
          free($1);
      }
    | IDENTIFIER opt_type_annot DEF_OP EMPTY_SET
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::SetDeclStmt($1, {}, loc);
          free($1);
      }
    | IDENTIFIER opt_type_annot DEF_OP LBRACE opt_arguments RBRACE
      {
          std::vector<std::unique_ptr<minifun::Expr>> elems;
          if ($5) {
              for (auto* e : *$5) {
                  elems.emplace_back(e);
              }
              delete $5;
          }
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::SetDeclStmt($1, std::move(elems), loc);
          free($1);
      }
    | IDENTIFIER opt_type_annot DEF_OP LBRACE dict_items RBRACE
      {
          std::vector<std::unique_ptr<minifun::Expr>> keys;
          std::vector<std::unique_ptr<minifun::Expr>> vals;
          if ($5) {
              for (size_t i = 0; i + 1 < $5->size(); i += 2) {
                  keys.emplace_back((*$5)[i]);
                  vals.emplace_back((*$5)[i + 1]);
              }
              delete $5;
          }
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::DictDeclStmt($1, std::move(keys), std::move(vals), loc);
          free($1);
      }
    | IDENTIFIER opt_type_annot CONST_OP expression
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::VarDeclStmt(
              $1,
              $2 == 1 ? "Bool" : "Int",
              std::unique_ptr<minifun::Expr>($4),
              /*isConst=*/true,
              loc
          );
          free($1);
      }
    | IDENTIFIER ASSIGN_ARROW expression
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::AssignStmt(
              $1,
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
          free($1);
      }
    | IDENTIFIER LBRACKET expression RBRACKET ASSIGN_ARROW expression
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::IndexAssignStmt(
              $1,
              std::unique_ptr<minifun::Expr>($3),
              std::unique_ptr<minifun::Expr>($6),
              loc
          );
          free($1);
      }
    | IDENTIFIER SWAP_ARROW swap_target
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          minifun::SourceLocation opLoc("", @2.first_line, @2.first_column);
          minifun::SwapTarget lhs($1, nullptr, loc);
          $$ = new minifun::SwapStmt(std::move(lhs), std::move(*$3), opLoc);
          delete $3;
          free($1);
      }
    | IDENTIFIER LBRACKET expression RBRACKET SWAP_ARROW swap_target
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          minifun::SourceLocation opLoc("", @5.first_line, @5.first_column);
          minifun::SwapTarget lhs($1, std::unique_ptr<minifun::Expr>($3), loc);
          $$ = new minifun::SwapStmt(std::move(lhs), std::move(*$6), opLoc);
          delete $6;
          free($1);
      }
    | IDENTIFIER PLUS_ASSIGN expression
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          minifun::SourceLocation opLoc("", @2.first_line, @2.first_column);
          auto bin = std::make_unique<minifun::BinaryExpr>(
              minifun::BinaryOp::Add,
              std::make_unique<minifun::VariableRef>($1, loc),
              std::unique_ptr<minifun::Expr>($3),
              opLoc
          );
          $$ = new minifun::AssignStmt($1, std::move(bin), loc);
          free($1);
      }
    | IDENTIFIER MINUS_ASSIGN expression
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          minifun::SourceLocation opLoc("", @2.first_line, @2.first_column);
          auto bin = std::make_unique<minifun::BinaryExpr>(
              minifun::BinaryOp::Sub,
              std::make_unique<minifun::VariableRef>($1, loc),
              std::unique_ptr<minifun::Expr>($3),
              opLoc
          );
          $$ = new minifun::AssignStmt($1, std::move(bin), loc);
          free($1);
      }
    | IDENTIFIER MUL_ASSIGN expression
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          minifun::SourceLocation opLoc("", @2.first_line, @2.first_column);
          auto bin = std::make_unique<minifun::BinaryExpr>(
              minifun::BinaryOp::Mul,
              std::make_unique<minifun::VariableRef>($1, loc),
              std::unique_ptr<minifun::Expr>($3),
              opLoc
          );
          $$ = new minifun::AssignStmt($1, std::move(bin), loc);
          free($1);
      }
    | IDENTIFIER DIV_ASSIGN expression
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          minifun::SourceLocation opLoc("", @2.first_line, @2.first_column);
          auto bin = std::make_unique<minifun::BinaryExpr>(
              minifun::BinaryOp::Div,
              std::make_unique<minifun::VariableRef>($1, loc),
              std::unique_ptr<minifun::Expr>($3),
              opLoc
          );
          $$ = new minifun::AssignStmt($1, std::move(bin), loc);
          free($1);
      }
    | PRINT
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::PrintStmt({}, loc);
      }
    | PRINT print_args
      {
          std::vector<std::unique_ptr<minifun::Expr>> args;
          if ($2) {
              for (auto* e : *$2) {
                  args.emplace_back(e);
              }
              delete $2;
          }
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::PrintStmt(std::move(args), loc);
      }
    | RETURN_ARROW expression
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::ReturnStmt(std::unique_ptr<minifun::Expr>($2), loc);
      }
    | pipe_expr PIPE PRINT
      {
          std::vector<std::unique_ptr<minifun::Expr>> args;
          args.emplace_back($1);
          minifun::SourceLocation loc("", @3.first_line, @3.first_column);
          auto* printStmt = new minifun::PrintStmt(std::move(args), loc);
          printStmt->setFromPipe(true);
          $$ = printStmt;
      }
    | pipe_expr PIPE PRINT LPAREN RPAREN
      {
          std::vector<std::unique_ptr<minifun::Expr>> args;
          args.emplace_back($1);
          minifun::SourceLocation loc("", @3.first_line, @3.first_column);
          auto* printStmt = new minifun::PrintStmt(std::move(args), loc);
          printStmt->setFromPipe(true);
          $$ = printStmt;
      }
    | pipe_expr
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::ExprStmt(std::unique_ptr<minifun::Expr>($1), loc);
      }
    | BREAK
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::BreakStmt(loc);
      }
    | CONTINUE
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::ContinueStmt(loc);
      }
    ;

compound_stmt
    : if_stmt
      {
          $$ = $1;
      }
    | WHILE expression block
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::WhileStmt(
              std::unique_ptr<minifun::Expr>($2),
              std::unique_ptr<minifun::BlockStmt>($3),
              loc
          );
      }
    | FOR IDENTIFIER IN expression DOTDOT expression block
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::ForRangeStmt(
              $2,
              std::unique_ptr<minifun::Expr>($4),
              std::unique_ptr<minifun::Expr>($6),
              /*inclusive=*/false,
              std::unique_ptr<minifun::BlockStmt>($7),
              loc
          );
          free($2);
      }
    | FOR IDENTIFIER IN expression DOTDOTEQ expression block
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::ForRangeStmt(
              $2,
              std::unique_ptr<minifun::Expr>($4),
              std::unique_ptr<minifun::Expr>($6),
              /*inclusive=*/true,
              std::unique_ptr<minifun::BlockStmt>($7),
              loc
          );
          free($2);
      }
    | FOR IDENTIFIER IN IDENTIFIER block
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::ForEachStmt(
              $2,
              $4,
              std::unique_ptr<minifun::BlockStmt>($5),
              loc
          );
          free($2);
          free($4);
      }
    | block
      {
          $$ = $1;
      }
    ;

branch_body
    : block
      { $$ = $1; }
    | simple_stmt
      { $$ = $1; }
    ;

if_stmt
    : pipe_expr QUESTION opt_seps IMPLIES branch_body
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::IfStmt(
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::BlockStmt>(wrapAsBlock($5)),
              nullptr,
              loc
          );
      }
    | pipe_expr QUESTION opt_seps IMPLIES branch_body ELSE branch_body
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::IfStmt(
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::BlockStmt>(wrapAsBlock($5)),
              std::unique_ptr<minifun::Stmt>(wrapAsBlock($7)),
              loc
          );
      }
    | pipe_expr QUESTION opt_seps IMPLIES branch_body ELSE if_stmt
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::IfStmt(
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::BlockStmt>(wrapAsBlock($5)),
              std::unique_ptr<minifun::Stmt>($7),
              loc
          );
      }
    ;

print_args
    : print_arg
      {
          $$ = new std::vector<minifun::Expr*>();
          $$->push_back($1);
      }
    | print_args COMMA print_arg
      {
          $1->push_back($3);
          $$ = $1;
      }
    ;

print_arg
    : STRING_LITERAL
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::StringLiteral($1, loc);
          free($1);
      }
    | expression
      {
          $$ = $1;
      }
    ;

swap_target
    : IDENTIFIER
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::SwapTarget($1, nullptr, loc);
          free($1);
      }
    | IDENTIFIER LBRACKET expression RBRACKET
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::SwapTarget($1, std::unique_ptr<minifun::Expr>($3), loc);
          free($1);
      }
    ;

builtin_fn
    : BUILTIN_LEN  { $$ = strdup("#"); }
    | BUILTIN_SUM  { $$ = strdup("\xe2\x88\x91"); }
    | BUILTIN_AVG  { $$ = strdup("\xce\xbc"); }
    ;

expression
    : pipe_expr
      {
          $$ = $1;
      }
    ;

pipe_expr
    : logical_or
      {
          $$ = $1;
      }
    | pipe_expr PIPE IDENTIFIER LPAREN opt_arguments RPAREN
      {
          std::vector<std::unique_ptr<minifun::Expr>> args;
          args.emplace_back($1);
          if ($5) {
              for (auto* e : *$5) {
                  args.emplace_back(e);
              }
              delete $5;
          }
          minifun::SourceLocation loc("", @3.first_line, @3.first_column);
          auto* pipeCall = new minifun::CallExpr($3, std::move(args), loc);
          pipeCall->setFromPipe(true);
          $$ = pipeCall;
          free($3);
      }
    | pipe_expr PIPE builtin_fn LPAREN opt_arguments RPAREN
      {
          std::vector<std::unique_ptr<minifun::Expr>> args;
          args.emplace_back($1);
          if ($5) {
              for (auto* e : *$5) {
                  args.emplace_back(e);
              }
              delete $5;
          }
          minifun::SourceLocation loc("", @3.first_line, @3.first_column);
          auto* pipeCall = new minifun::CallExpr($3, std::move(args), loc);
          pipeCall->setFromPipe(true);
          $$ = pipeCall;
          free($3);
      }
    | pipe_expr PIPE builtin_fn
      {
          std::vector<std::unique_ptr<minifun::Expr>> args;
          args.emplace_back($1);
          minifun::SourceLocation loc("", @3.first_line, @3.first_column);
          auto* pipeCall = new minifun::CallExpr($3, std::move(args), loc);
          pipeCall->setFromPipe(true);
          $$ = pipeCall;
          free($3);
      }
    ;

logical_or
    : logical_and
      {
          $$ = $1;
      }
    | logical_or OR logical_and
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::Or,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    ;

logical_and
    : equality
      {
          $$ = $1;
      }
    | logical_and AND equality
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::And,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    ;

equality
    : relational
      {
          $$ = $1;
      }
    | equality EQ relational
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::Eq,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    | equality NEQ relational
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::Neq,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    ;

relational
    : additive
      {
          $$ = $1;
      }
    | relational LT additive
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::Lt,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    | relational LE additive
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::Le,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    | relational GT additive
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::Gt,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    | relational GE additive
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::Ge,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    | relational IN IDENTIFIER
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::InExpr(std::unique_ptr<minifun::Expr>($1), $3, loc);
          free($3);
      }
    | relational NOT_IN IDENTIFIER
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          auto inNode = std::make_unique<minifun::InExpr>(std::unique_ptr<minifun::Expr>($1), $3, loc);
          $$ = new minifun::UnaryExpr(minifun::UnaryOp::Not, std::move(inNode), loc);
          free($3);
      }
    ;

additive
    : multiplicative
      {
          $$ = $1;
      }
    | additive PLUS multiplicative
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::Add,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    | additive MINUS multiplicative
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::Sub,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    ;

multiplicative
    : unary
      {
          $$ = $1;
      }
    | multiplicative STAR unary
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::Mul,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    | multiplicative SLASH unary
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::Div,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    | multiplicative PERCENT unary
      {
          minifun::SourceLocation loc("", @2.first_line, @2.first_column);
          $$ = new minifun::BinaryExpr(
              minifun::BinaryOp::Mod,
              std::unique_ptr<minifun::Expr>($1),
              std::unique_ptr<minifun::Expr>($3),
              loc
          );
      }
    ;

unary
    : primary
      {
          $$ = $1;
      }
    | MINUS unary
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::UnaryExpr(
              minifun::UnaryOp::Neg,
              std::unique_ptr<minifun::Expr>($2),
              loc
          );
      }
    | NOT unary
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::UnaryExpr(
              minifun::UnaryOp::Not,
              std::unique_ptr<minifun::Expr>($2),
              loc
          );
      }
    ;

primary
    : INTEGER_LITERAL
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::IntegerLiteral($1, loc);
      }
    | TRUE_LIT
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::BoolLiteral(true, loc);
      }
    | FALSE_LIT
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::BoolLiteral(false, loc);
      }
    | IDENTIFIER
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::VariableRef($1, loc);
          free($1);
      }
    | IDENTIFIER LBRACKET expression RBRACKET
      {
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::IndexExpr($1, std::unique_ptr<minifun::Expr>($3), loc);
          free($1);
      }
    | IDENTIFIER LPAREN opt_arguments RPAREN
      {
          std::vector<std::unique_ptr<minifun::Expr>> args;
          if ($3) {
              for (auto* e : *$3) {
                  args.emplace_back(e);
              }
              delete $3;
          }
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::CallExpr($1, std::move(args), loc);
          free($1);
      }
    | builtin_fn LPAREN opt_arguments RPAREN
      {
          std::vector<std::unique_ptr<minifun::Expr>> args;
          if ($3) {
              for (auto* e : *$3) {
                  args.emplace_back(e);
              }
              delete $3;
          }
          minifun::SourceLocation loc("", @1.first_line, @1.first_column);
          $$ = new minifun::CallExpr($1, std::move(args), loc);
          free($1);
      }
    | LPAREN expression RPAREN
      {
          $$ = $2;
      }
    ;

opt_arguments
    : /* empty */
      {
          $$ = new std::vector<minifun::Expr*>();
      }
    | arguments
      {
          $$ = $1;
      }
    ;

arguments
    : expression
      {
          $$ = new std::vector<minifun::Expr*>();
          $$->push_back($1);
      }
    | arguments COMMA expression
      {
          $1->push_back($3);
          $$ = $1;
      }
    ;

dict_items
    : expression COLON expression
      {
          $$ = new std::vector<minifun::Expr*>();
          $$->push_back($1);
          $$->push_back($3);
      }
    | dict_items COMMA expression COLON expression
      {
          $1->push_back($3);
          $1->push_back($5);
          $$ = $1;
      }
    ;

%%

void yyerror(minifun::Program** /*out_program*/, minifun::DiagnosticEngine* diag, const char* s) {
    minifun::SourceLocation loc("", yylloc.first_line, yylloc.first_column);
    std::string msg = s ? s : "syntax error";

    // 若在期待 IDENTIFIER 的位置出現保留符號（例如 ∀ ↻ ∈ ... 或 ƒ ↻()），
    // 或在宣告運算子 ≔ / ≡ 前使用保留符號（例如 ↻ ≔ 10），給出明確診斷
    static const char* kReservedSymbols[] = {
        "ƒ", "▶", "∎", "≔", "≡", "←", "⇄", "→", "⇒", "▷",
        "?", "✕", "↻", "∀", "⇥", "↩", "∈", "∉",
        "∅", "∧", "∨", "¬", "⊤", "⊥", "✎", "#", "∑",
        "μ", "ℤ", "ℬ"
    };
    if (msg.find("expecting IDENTIFIER") != std::string::npos) {
        for (const char* sym : kReservedSymbols) {
            std::string needle = std::string("unexpected ") + sym + ",";
            if (msg.find(needle) != std::string::npos) {
                msg = std::string("Cannot use reserved symbol '") + sym +
                      "' as a variable/identifier name (" + msg + ")";
                break;
            }
        }
    } else if (msg.find("unexpected ≔") != std::string::npos ||
               msg.find("unexpected ≡") != std::string::npos) {
        msg = "Cannot use a reserved symbol as a variable/constant name before '≔'/'≡' (" + msg + ")";
    }

    // 視覺相近符號防呆提示：∎ (Q.E.D.) vs ■ (方塊變數)；× (乘號) vs ✕ (else)
    if (msg.find("unexpected ∎") != std::string::npos) {
        msg += " [Hint: '∎' (U+220E) is Q.E.D. program end; use '□' or '■' (U+25A0) for a square variable]";
    } else if (msg.find("unexpected ×") != std::string::npos &&
               (msg.find("expecting }") != std::string::npos || msg.find("expecting ✕") != std::string::npos)) {
        msg += " [Hint: '×' (U+00D7) is multiplication; use '✕' (U+2715) for the else-branch]";
    } else if (msg.find("unexpected ✕") != std::string::npos) {
        msg += " [Hint: '✕' (U+2715) is the else-branch symbol; use '×' (U+00D7) for multiplication]";
    }

    // 未知符號（lexer 錯誤）不顯示後面的 ", expecting ..."，避免誤導
    const std::string unrec = "unexpected unrecognized symbol";
    size_t unrecPos = msg.find(unrec);
    if (unrecPos != std::string::npos) {
        msg = msg.substr(0, unrecPos + unrec.size());
    }

    if (diag) {
        diag->error(loc, msg);
    } else {
        std::fprintf(stderr, "%d:%d: error: %s\n", loc.line, loc.column, msg.c_str());
    }
}
