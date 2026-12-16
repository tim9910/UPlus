#pragma once

#include "diagnostic.hpp"
#include <string>
#include <vector>
#include <memory>
#include <iostream>

namespace minifun {

/// AST 抽象基底節點
class ASTNode {
public:
    virtual ~ASTNode() = default;
    virtual void dump(std::ostream& os, int indent = 0) const = 0;

    const SourceLocation& location() const { return loc_; }
    void setLocation(const SourceLocation& loc) { loc_ = loc; }

protected:
    SourceLocation loc_;
};

/// 運算式抽象基底節點
class Expr : public ASTNode {
public:
    ~Expr() override = default;
};

/// 敘述抽象基底節點
class Stmt : public ASTNode {
public:
    ~Stmt() override = default;
};

/// 整數常值節點 (32-bit signed integer)
class IntegerLiteral : public Expr {
public:
    IntegerLiteral(int64_t val, SourceLocation loc = {})
        : value_(val) { loc_ = std::move(loc); }

    int64_t value() const { return value_; }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    int64_t value_;
};

/// 布林常值節點 (true / false)
class BoolLiteral : public Expr {
public:
    BoolLiteral(bool val, SourceLocation loc = {})
        : value_(val) { loc_ = std::move(loc); }

    bool value() const { return value_; }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    bool value_;
};

/// 字串常值節點
class StringLiteral : public Expr {
public:
    StringLiteral(std::string val, SourceLocation loc = {})
        : value_(std::move(val)) { loc_ = std::move(loc); }

    const std::string& value() const { return value_; }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string value_;
};

/// 變數 / 參數參考節點
class VariableRef : public Expr {
public:
    VariableRef(std::string name, SourceLocation loc = {})
        : name_(std::move(name)) { loc_ = std::move(loc); }

    const std::string& name() const { return name_; }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string name_;
};

/// 一元運算子種類
enum class UnaryOp {
    Neg,
    Not
};

std::string unaryOpToString(UnaryOp op);

/// 一元運算式節點 (-expr, not expr)
class UnaryExpr : public Expr {
public:
    UnaryExpr(UnaryOp op, std::unique_ptr<Expr> operand, SourceLocation loc = {})
        : op_(op), operand_(std::move(operand)) { loc_ = std::move(loc); }

    UnaryOp op() const { return op_; }
    const Expr* operand() const { return operand_.get(); }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    UnaryOp op_;
    std::unique_ptr<Expr> operand_;
};

/// 二元運算子種類
enum class BinaryOp {
    Add,
    Sub,
    Mul,
    Div,
    Mod,
    Eq,
    Neq,
    Lt,
    Le,
    Gt,
    Ge,
    And,
    Or
};

std::string binaryOpToString(BinaryOp op);

/// 二元運算式節點
class BinaryExpr : public Expr {
public:
    BinaryExpr(BinaryOp op, std::unique_ptr<Expr> lhs, std::unique_ptr<Expr> rhs, SourceLocation loc = {})
        : op_(op), lhs_(std::move(lhs)), rhs_(std::move(rhs)) { loc_ = std::move(loc); }

    BinaryOp op() const { return op_; }
    const Expr* lhs() const { return lhs_.get(); }
    const Expr* rhs() const { return rhs_.get(); }

    void dump(std::ostream& os, int indent = 0) const override;

private:
    BinaryOp op_;
    std::unique_ptr<Expr> lhs_;
    std::unique_ptr<Expr> rhs_;
};

/// 函式呼叫運算式節點
class CallExpr : public Expr {
public:
    CallExpr(std::string callee, std::vector<std::unique_ptr<Expr>> args, SourceLocation loc = {})
        : callee_(std::move(callee)), args_(std::move(args)) { loc_ = std::move(loc); }

    const std::string& callee() const { return callee_; }
    const std::vector<std::unique_ptr<Expr>>& args() const { return args_; }

    bool fromPipe() const { return fromPipe_; }
    void setFromPipe(bool v) { fromPipe_ = v; }

    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string callee_;
    std::vector<std::unique_ptr<Expr>> args_;
    bool fromPipe_ = false;
};

/// 陣列元素索引讀取節點 arr[idx]
class IndexExpr : public Expr {
public:
    IndexExpr(std::string arrayName, std::unique_ptr<Expr> indexExpr, SourceLocation loc = {})
        : arrayName_(std::move(arrayName)), indexExpr_(std::move(indexExpr)) { loc_ = std::move(loc); }

    const std::string& arrayName() const { return arrayName_; }
    const Expr* indexExpr() const { return indexExpr_.get(); }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string arrayName_;
    std::unique_ptr<Expr> indexExpr_;
};

/// 集合成員測試節點 elem in set（結果為 0 / 1）
class InExpr : public Expr {
public:
    InExpr(std::unique_ptr<Expr> elem, std::string setName, SourceLocation loc = {})
        : elem_(std::move(elem)), setName_(std::move(setName)) { loc_ = std::move(loc); }

    const Expr* elem() const { return elem_.get(); }
    const std::string& setName() const { return setName_; }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::unique_ptr<Expr> elem_;
    std::string setName_;
};

/// 區塊敘述節點 { stmt* }
class BlockStmt : public Stmt {
public:
    BlockStmt(std::vector<std::unique_ptr<Stmt>> stmts = {}, SourceLocation loc = {})
        : stmts_(std::move(stmts)) { loc_ = std::move(loc); }

    void addStatement(std::unique_ptr<Stmt> stmt) {
        stmts_.push_back(std::move(stmt));
    }

    const std::vector<std::unique_ptr<Stmt>>& statements() const { return stmts_; }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::vector<std::unique_ptr<Stmt>> stmts_;
};

/// 運算式敘述節點
class ExprStmt : public Stmt {
public:
    ExprStmt(std::unique_ptr<Expr> expr, SourceLocation loc = {})
        : expr_(std::move(expr)) { loc_ = std::move(loc); }

    const Expr* expr() const { return expr_.get(); }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::unique_ptr<Expr> expr_;
};

/// 回傳敘述節點 return expr
class ReturnStmt : public Stmt {
public:
    ReturnStmt(std::unique_ptr<Expr> value, SourceLocation loc = {})
        : value_(std::move(value)) { loc_ = std::move(loc); }

    const Expr* value() const { return value_.get(); }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::unique_ptr<Expr> value_;
};

/// 螢幕輸出敘述節點 print(arg1, arg2, ...)
class PrintStmt : public Stmt {
public:
    PrintStmt(std::vector<std::unique_ptr<Expr>> args, SourceLocation loc = {})
        : args_(std::move(args)) { loc_ = std::move(loc); }

    const std::vector<std::unique_ptr<Expr>>& args() const { return args_; }

    bool fromPipe() const { return fromPipe_; }
    void setFromPipe(bool v) { fromPipe_ = v; }

    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::vector<std::unique_ptr<Expr>> args_;
    bool fromPipe_ = false;
};

class VarDeclStmt : public Stmt {
public:
    VarDeclStmt(std::string name,
                std::string typeName,
                std::unique_ptr<Expr> initExpr,
                bool isConst,
                SourceLocation loc = {})
        : name_(std::move(name)),
          typeName_(std::move(typeName)),
          initExpr_(std::move(initExpr)),
          isConst_(isConst) { loc_ = std::move(loc); }

    const std::string& name() const { return name_; }
    const std::string& typeName() const { return typeName_; }
    const Expr* initExpr() const { return initExpr_.get(); }
    bool isConst() const { return isConst_; }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string name_;
    std::string typeName_;
    std::unique_ptr<Expr> initExpr_;
    bool isConst_;
};

class AssignStmt : public Stmt {
public:
    AssignStmt(std::string targetName, std::unique_ptr<Expr> valueExpr, SourceLocation loc = {})
        : targetName_(std::move(targetName)),
          valueExpr_(std::move(valueExpr)) { loc_ = std::move(loc); }

    const std::string& targetName() const { return targetName_; }
    const Expr* valueExpr() const { return valueExpr_.get(); }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string targetName_;
    std::unique_ptr<Expr> valueExpr_;
};

/// 條件判斷敘述節點 if cond { ... } else ...
class IfStmt : public Stmt {
public:
    IfStmt(std::unique_ptr<Expr> cond,
           std::unique_ptr<BlockStmt> thenBlock,
           std::unique_ptr<Stmt> elseBranch = nullptr,
           SourceLocation loc = {})
        : cond_(std::move(cond)),
          thenBlock_(std::move(thenBlock)),
          elseBranch_(std::move(elseBranch)) { loc_ = std::move(loc); }

    const Expr* cond() const { return cond_.get(); }
    const BlockStmt* thenBlock() const { return thenBlock_.get(); }
    const Stmt* elseBranch() const { return elseBranch_.get(); }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::unique_ptr<Expr> cond_;
    std::unique_ptr<BlockStmt> thenBlock_;
    std::unique_ptr<Stmt> elseBranch_;
};

/// While 迴圈敘述節點 while cond { ... }
class WhileStmt : public Stmt {
public:
    WhileStmt(std::unique_ptr<Expr> cond,
              std::unique_ptr<BlockStmt> body,
              SourceLocation loc = {})
        : cond_(std::move(cond)), body_(std::move(body)) { loc_ = std::move(loc); }

    const Expr* cond() const { return cond_.get(); }
    const BlockStmt* body() const { return body_.get(); }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::unique_ptr<Expr> cond_;
    std::unique_ptr<BlockStmt> body_;
};

/// 範圍迴圈敘述節點 for i in start..end { ... } / start..=end
class ForRangeStmt : public Stmt {
public:
    ForRangeStmt(std::string varName,
                 std::unique_ptr<Expr> startExpr,
                 std::unique_ptr<Expr> endExpr,
                 bool inclusive,
                 std::unique_ptr<BlockStmt> body,
                 SourceLocation loc = {})
        : varName_(std::move(varName)),
          startExpr_(std::move(startExpr)),
          endExpr_(std::move(endExpr)),
          inclusive_(inclusive),
          body_(std::move(body)) { loc_ = std::move(loc); }

    const std::string& varName() const { return varName_; }
    const Expr* startExpr() const { return startExpr_.get(); }
    const Expr* endExpr() const { return endExpr_.get(); }
    bool inclusive() const { return inclusive_; }
    const BlockStmt* body() const { return body_.get(); }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string varName_;
    std::unique_ptr<Expr> startExpr_;
    std::unique_ptr<Expr> endExpr_;
    bool inclusive_;
    std::unique_ptr<BlockStmt> body_;
};

/// Break / Continue 控制敘述
class BreakStmt : public Stmt {
public:
    explicit BreakStmt(SourceLocation loc = {}) { loc_ = std::move(loc); }
    void dump(std::ostream& os, int indent = 0) const override;
};

class ContinueStmt : public Stmt {
public:
    explicit ContinueStmt(SourceLocation loc = {}) { loc_ = std::move(loc); }
    void dump(std::ostream& os, int indent = 0) const override;
};

/// 固定長度陣列宣告節點 def arr <- [e1, e2, ...]
class ArrayDeclStmt : public Stmt {
public:
    ArrayDeclStmt(std::string name,
                  std::vector<std::unique_ptr<Expr>> elements,
                  SourceLocation loc = {})
        : name_(std::move(name)), elements_(std::move(elements)) { loc_ = std::move(loc); }

    const std::string& name() const { return name_; }
    const std::vector<std::unique_ptr<Expr>>& elements() const { return elements_; }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string name_;
    std::vector<std::unique_ptr<Expr>> elements_;
};

/// 集合宣告節點 def s <- {e1, e2, ...}（重複元素於執行期自動去除）
class SetDeclStmt : public Stmt {
public:
    SetDeclStmt(std::string name,
                std::vector<std::unique_ptr<Expr>> elements,
                SourceLocation loc = {})
        : name_(std::move(name)), elements_(std::move(elements)) { loc_ = std::move(loc); }

    const std::string& name() const { return name_; }
    const std::vector<std::unique_ptr<Expr>>& elements() const { return elements_; }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string name_;
    std::vector<std::unique_ptr<Expr>> elements_;
};

/// 字典宣告節點 def d <- {k1: v1, k2: v2, ...}（鍵與值皆為 Int，重複鍵以後者覆蓋）
class DictDeclStmt : public Stmt {
public:
    DictDeclStmt(std::string name,
                 std::vector<std::unique_ptr<Expr>> keys,
                 std::vector<std::unique_ptr<Expr>> values,
                 SourceLocation loc = {})
        : name_(std::move(name)), keys_(std::move(keys)), values_(std::move(values)) { loc_ = std::move(loc); }

    const std::string& name() const { return name_; }
    const std::vector<std::unique_ptr<Expr>>& keys() const { return keys_; }
    const std::vector<std::unique_ptr<Expr>>& values() const { return values_; }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string name_;
    std::vector<std::unique_ptr<Expr>> keys_;
    std::vector<std::unique_ptr<Expr>> values_;
};

/// 集合走訪迴圈節點 for x in set { ... }
class ForEachStmt : public Stmt {
public:
    ForEachStmt(std::string varName,
                std::string setName,
                std::unique_ptr<BlockStmt> body,
                SourceLocation loc = {})
        : varName_(std::move(varName)),
          setName_(std::move(setName)),
          body_(std::move(body)) { loc_ = std::move(loc); }

    const std::string& varName() const { return varName_; }
    const std::string& setName() const { return setName_; }
    const BlockStmt* body() const { return body_.get(); }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string varName_;
    std::string setName_;
    std::unique_ptr<BlockStmt> body_;
};

/// 陣列元素賦值節點 arr[idx] <- expr
class IndexAssignStmt : public Stmt {
public:
    IndexAssignStmt(std::string arrayName,
                    std::unique_ptr<Expr> indexExpr,
                    std::unique_ptr<Expr> valueExpr,
                    SourceLocation loc = {})
        : arrayName_(std::move(arrayName)),
          indexExpr_(std::move(indexExpr)),
          valueExpr_(std::move(valueExpr)) { loc_ = std::move(loc); }

    const std::string& arrayName() const { return arrayName_; }
    const Expr* indexExpr() const { return indexExpr_.get(); }
    const Expr* valueExpr() const { return valueExpr_.get(); }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string arrayName_;
    std::unique_ptr<Expr> indexExpr_;
    std::unique_ptr<Expr> valueExpr_;
};

/// Swap 目標（變數或陣列元素）
struct SwapTarget {
    std::string name;
    std::unique_ptr<Expr> indexExpr; // nullptr 代表一般變數
    SourceLocation loc;

    SwapTarget(std::string n, std::unique_ptr<Expr> idx = nullptr, SourceLocation l = {})
        : name(std::move(n)), indexExpr(std::move(idx)), loc(std::move(l)) {}
};

class SwapStmt : public Stmt {
public:
    SwapStmt(SwapTarget lhs, SwapTarget rhs, SourceLocation loc = {})
        : lhs_(std::move(lhs)), rhs_(std::move(rhs)) { loc_ = std::move(loc); }

    const SwapTarget& lhs() const { return lhs_; }
    const SwapTarget& rhs() const { return rhs_; }
    void dump(std::ostream& os, int indent = 0) const override;

private:
    SwapTarget lhs_;
    SwapTarget rhs_;
};

/// 函式參數宣告
struct Param {
    std::string name;
    std::string typeName; // 預設 "Int"
    SourceLocation loc;

    Param(std::string n, std::string t, SourceLocation l = {})
        : name(std::move(n)), typeName(std::move(t)), loc(std::move(l)) {}
};

/// 函式定義節點 (支援單行表達式 = expr 或區塊 { stmt* })
class FunctionDecl : public ASTNode {
public:
    FunctionDecl(std::string name,
                 std::vector<Param> params,
                 std::string returnType,
                 std::unique_ptr<Expr> body,
                 SourceLocation loc = {})
        : name_(std::move(name)),
          params_(std::move(params)),
          returnType_(std::move(returnType)),
          body_(std::move(body)) { loc_ = std::move(loc); }

    FunctionDecl(std::string name,
                 std::vector<Param> params,
                 std::string returnType,
                 std::unique_ptr<BlockStmt> bodyBlock,
                 SourceLocation loc = {})
        : name_(std::move(name)),
          params_(std::move(params)),
          returnType_(std::move(returnType)),
          bodyBlock_(std::move(bodyBlock)) { loc_ = std::move(loc); }

    const std::string& name() const { return name_; }
    const std::vector<Param>& params() const { return params_; }
    const std::string& returnType() const { return returnType_; }
    const Expr* body() const { return body_.get(); }
    const BlockStmt* bodyBlock() const { return bodyBlock_.get(); }
    bool isBlockBody() const { return bodyBlock_ != nullptr; }

    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::string name_;
    std::vector<Param> params_;
    std::string returnType_;
    std::unique_ptr<Expr> body_;
    std::unique_ptr<BlockStmt> bodyBlock_;
};

class Program : public ASTNode {
public:
    Program() = default;

    void addFunction(std::unique_ptr<FunctionDecl> func) {
        functions_.push_back(std::move(func));
    }

    const std::vector<std::unique_ptr<FunctionDecl>>& functions() const {
        return functions_;
    }

    void dump(std::ostream& os, int indent = 0) const override;

private:
    std::vector<std::unique_ptr<FunctionDecl>> functions_;
};

std::unique_ptr<Program> parseFile(const std::string& filename, DiagnosticEngine& diag);
int dumpTokens(const std::string& filename, std::ostream& os);
std::unique_ptr<Program> parseString(const std::string& source, const std::string& filename, DiagnosticEngine& diag);

} // namespace minifun
