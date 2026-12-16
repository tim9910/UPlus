#pragma once

#include "ast.hpp"
#include "diagnostic.hpp"

#include <llvm/IR/LLVMContext.h>
#include <llvm/IR/Module.h>
#include <llvm/IR/IRBuilder.h>
#include <llvm/IR/Value.h>
#include <llvm/IR/Function.h>
#include <llvm/IR/Instructions.h>
#include <llvm/IR/Verifier.h>
#include <llvm/Support/raw_ostream.h>

#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace minifun {

/// LLVM IR 程式碼產生器：將已通過語意分析之 AST 節點轉換為 LLVM IR
class LLVMCodegen {
public:
    explicit LLVMCodegen(const std::string& moduleName, DiagnosticEngine& diag);
    ~LLVMCodegen() = default;

    /// 產生整個程式的 LLVM IR，成功回傳 true
    bool generate(const Program& program);

    /// 使用 LLVM Verifier 驗證產生的 Module
    bool verify() const;

    /// 印出 LLVM IR 到指定的 raw_ostream
    void dump(llvm::raw_ostream& os) const;

    /// 輸出 .ll 檔案
    bool emitLLVMIR(const std::string& outputPath) const;

    /// 取得底層 LLVM Module
    llvm::Module* module() const { return module_.get(); }
    llvm::LLVMContext& context() { return context_; }

private:
    struct LocalVarInfo {
        llvm::AllocaInst* alloca{nullptr};
        llvm::ArrayType* arrayType{nullptr}; // nullptr 表示純量 Int / Bool
        size_t arraySize{0};
        llvm::AllocaInst* setCount{nullptr}; // 非 nullptr 表示集合/字典（alloca 為元素 / 鍵緩衝區）
        llvm::AllocaInst* dictVals{nullptr}; // 非 nullptr 表示字典（與鍵緩衝區平行的值緩衝區）
        bool isBool{false};                  // true 表示布林型別（print 輸出 TRUE / FALSE）
    };

    struct LoopTarget {
        llvm::BasicBlock* continueBB;
        llvm::BasicBlock* breakBB;
    };

    static constexpr uint32_t kSetCapacity = 64;

    llvm::Value* codegenExpr(const Expr* expr);
    bool isBoolExpr(const Expr* expr) const;
    llvm::Value* codegenSwapTargetPtr(const SwapTarget& target);
    bool codegenStmt(const Stmt* stmt);
    bool codegenBlock(const BlockStmt* block, bool createScope = true);
    bool codegenPrintStmt(const PrintStmt* stmt);
    bool codegenSetDecl(const SetDeclStmt* stmt);
    bool codegenDictDecl(const DictDeclStmt* stmt);
    bool codegenSetUpdate(const AssignStmt* stmt, const LocalVarInfo* info);
    bool codegenForEachStmt(const ForEachStmt* stmt);
    bool codegenIfStmt(const IfStmt* stmt);
    bool codegenWhileStmt(const WhileStmt* stmt);
    bool codegenForRangeStmt(const ForRangeStmt* stmt);
    llvm::Function* codegenFunction(const FunctionDecl* func);
    llvm::FunctionCallee getPrintfFunction();
    llvm::Function* getOrCreateSetFindHelper();
    llvm::Function* getOrCreateSetAddHelper();
    llvm::Function* getOrCreateSetRemoveHelper();
    llvm::Function* getOrCreateSetPrintHelper();
    llvm::Function* getOrCreateDictPutHelper();
    llvm::Function* getOrCreateDictGetHelper();
    llvm::Function* getOrCreateDictPrintHelper();
    llvm::Function* getOrCreateSumHelper();
    llvm::Function* getOrCreateAvgHelper();
    llvm::Function* getOrCreateBoundsCheckHelper();
    llvm::Function* getOrCreateDivCheckHelper();

    void pushScope();
    void popScope();
    const LocalVarInfo* lookupVar(const std::string& name) const;
    llvm::AllocaInst* createEntryBlockAlloca(llvm::Function* func,
                                             const std::string& name,
                                             llvm::Type* type);
    static std::string mangleFunctionName(const std::string& name);
    static std::string sanitizeLLVMName(const std::string& name);

private:
    DiagnosticEngine& diag_;
    llvm::LLVMContext context_;
    std::unique_ptr<llvm::Module> module_;
    llvm::IRBuilder<> builder_;
    std::vector<std::unordered_map<std::string, LocalVarInfo>> scopeStack_;
    std::vector<LoopTarget> loopStack_;
    std::unordered_set<std::string> boolFuncs_;
};

} // namespace minifun
