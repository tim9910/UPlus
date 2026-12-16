#pragma once

#include "ast.hpp"
#include "diagnostic.hpp"
#include "symbol_table.hpp"

namespace minifun {

/// 語意分析器：負責名稱解析、型別檢查、符號表維護及語意規則驗證
class SemanticAnalyzer {
public:
    explicit SemanticAnalyzer(DiagnosticEngine& diag)
        : diag_(diag) {}

    /// 執行完整語意檢查，若全部檢查通過回傳 true，否則回傳 false
    bool analyze(const Program& program);

    const SymbolTable& symbolTable() const { return symTable_; }

private:
    // 第一階段：註冊所有函式簽章
    void collectFunctions(const Program& program);

    // 第二階段：檢查每個函式的本體與語意規則
    void checkFunction(const FunctionDecl& func);
    void checkBlock(const BlockStmt* block, bool createScope = true);
    void checkStmt(const Stmt* stmt);
    void checkExpr(const Expr* expr);

    // 檢查 main 函式之合法性
    void checkMainFunction(const Program& program);

private:
    DiagnosticEngine& diag_;
    SymbolTable symTable_;
    std::string currentFunctionName_;
    int loopDepth_{0};
};

} // namespace minifun
