#pragma once

#include "diagnostic.hpp"
#include <string>
#include <vector>
#include <unordered_map>
#include <memory>
#include <optional>

namespace minifun {

struct VariableSymbol {
    std::string name;
    std::string type;
    SourceLocation loc;
    bool isConst{false};
    bool isArray{false};
    size_t arraySize{0};
    bool isSet{false};
    bool isDict{false}; 
};


struct FunctionSymbol {
    std::string name;
    std::vector<std::string> paramTypes;
    std::string returnType;
    SourceLocation loc;
};


class Scope {
public:
    explicit Scope(Scope* parent = nullptr) : parent_(parent) {}

    Scope* parent() const { return parent_; }

    bool define(const VariableSymbol& sym) {
        if (vars_.find(sym.name) != vars_.end()) {
            return false;
        }
        vars_[sym.name] = sym;
        return true;
    }

    std::optional<VariableSymbol> lookup(const std::string& name) const {
        auto it = vars_.find(name);
        if (it != vars_.end()) {
            return it->second;
        }
        if (parent_) {
            return parent_->lookup(name);
        }
        return std::nullopt;
    }

private:
    Scope* parent_{nullptr};
    std::unordered_map<std::string, VariableSymbol> vars_;
};

class SymbolTable {
public:
    SymbolTable() {
        currentScope_ = &globalScope_;
    }
    
    bool defineFunction(const FunctionSymbol& func) {
        if (functions_.find(func.name) != functions_.end()) {
            return false; // 重複定義函式
        }
        functions_[func.name] = func;
        return true;
    }

    std::optional<FunctionSymbol> lookupFunction(const std::string& name) const {
        auto it = functions_.find(name);
        if (it != functions_.end()) {
            return it->second;
        }
        return std::nullopt;
    }

    const std::unordered_map<std::string, FunctionSymbol>& functions() const {
        return functions_;
    }

    // --- 作用域與變數符號管理 ---
    void enterScope() {
        scopes_.push_back(std::make_unique<Scope>(currentScope_));
        currentScope_ = scopes_.back().get();
    }

    void exitScope() {
        if (currentScope_ && currentScope_->parent()) {
            currentScope_ = currentScope_->parent();
        }
    }

    bool defineVariable(const VariableSymbol& var) {
        if (!currentScope_) return false;
        return currentScope_->define(var);
    }

    std::optional<VariableSymbol> lookupVariable(const std::string& name) const {
        if (!currentScope_) return std::nullopt;
        return currentScope_->lookup(name);
    }

    void clear() {
        functions_.clear();
        scopes_.clear();
        globalScope_ = Scope(nullptr);
        currentScope_ = &globalScope_;
    }

private:
    std::unordered_map<std::string, FunctionSymbol> functions_;
    Scope globalScope_{nullptr};
    Scope* currentScope_{&globalScope_};
    std::vector<std::unique_ptr<Scope>> scopes_;
};

} // namespace minifun
