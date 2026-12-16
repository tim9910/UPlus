#include "semantic.hpp"

namespace minifun {

bool SemanticAnalyzer::analyze(const Program& program) {
    symTable_.clear();

    // 1. 第一階段：註冊所有函式簽章
    collectFunctions(program);

    // 2. 檢查 main 函式之合法性
    checkMainFunction(program);

    // 3. 第二階段：逐一檢查每個函式內部語意
    for (const auto& func : program.functions()) {
        checkFunction(*func);
    }

    return !diag_.hasErrors();
}

void SemanticAnalyzer::collectFunctions(const Program& program) {
    for (const auto& func : program.functions()) {
        std::vector<std::string> paramTypes;
        for (const auto& p : func->params()) {
            paramTypes.push_back(p.typeName);
        }

        FunctionSymbol sym{
            func->name(),
            std::move(paramTypes),
            func->returnType(),
            func->location()
        };

        if (!symTable_.defineFunction(sym)) {
            diag_.error(func->location(), "Redefinition of function '" + func->name() + "'");
        }
    }
}

void SemanticAnalyzer::checkMainFunction(const Program& program) {
    (void)program;
    auto mainFunc = symTable_.lookupFunction("main");
    if (!mainFunc) {
        diag_.error(SourceLocation("", 1, 1), "Missing main entry ('▶ { ... }' or script ending with '∎') in program");
        return;
    }

    if (!mainFunc->paramTypes.empty()) {
        diag_.error(mainFunc->loc, "'▶' (main) entry must not take any arguments");
    }

    if (mainFunc->returnType != "Int") {
        diag_.error(mainFunc->loc, "'▶' (main) entry must return 'ℤ' (Int), found '" + mainFunc->returnType + "'");
    }
}

void SemanticAnalyzer::checkFunction(const FunctionDecl& func) {
    currentFunctionName_ = func.name();

    if (func.returnType() != "Int" && func.returnType() != "Bool") {
        diag_.error(func.location(), "Function '" + func.name() + "' return type must be 'ℤ' (Int) or 'ℬ' (Bool), found '" + func.returnType() + "'");
    }

    symTable_.enterScope();

    for (const auto& param : func.params()) {
        if (param.typeName != "Int" && param.typeName != "Bool") {
            diag_.error(param.loc, "Parameter '" + param.name + "' type must be 'ℤ' (Int) or 'ℬ' (Bool), found '" + param.typeName + "'");
        }

        VariableSymbol varSym{param.name, param.typeName, param.loc, /*isConst=*/false, /*isArray=*/false, 0};
        if (!symTable_.defineVariable(varSym)) {
            diag_.error(param.loc, "Duplicate parameter name '" + param.name + "' in function '" + func.name() + "'");
        }
    }

    if (func.body()) {
        checkExpr(func.body());
    } else if (func.bodyBlock()) {
        checkBlock(func.bodyBlock(), /*createScope=*/false);
    } else {
        diag_.error(func.location(), "Function '" + func.name() + "' missing body");
    }

    symTable_.exitScope();
    currentFunctionName_.clear();
}

void SemanticAnalyzer::checkBlock(const BlockStmt* block, bool createScope) {
    if (!block) return;
    if (createScope) {
        symTable_.enterScope();
    }
    for (const auto& stmt : block->statements()) {
        checkStmt(stmt.get());
    }
    if (createScope) {
        symTable_.exitScope();
    }
}

void SemanticAnalyzer::checkStmt(const Stmt* stmt) {
    if (!stmt) return;

    if (auto block = dynamic_cast<const BlockStmt*>(stmt)) {
        checkBlock(block, /*createScope=*/true);
        return;
    }

    if (auto exprStmt = dynamic_cast<const ExprStmt*>(stmt)) {
        checkExpr(exprStmt->expr());
        return;
    }

    if (auto retStmt = dynamic_cast<const ReturnStmt*>(stmt)) {
        checkExpr(retStmt->value());
        return;
    }

    if (auto printStmt = dynamic_cast<const PrintStmt*>(stmt)) {
        for (const auto& arg : printStmt->args()) {
            if (dynamic_cast<const StringLiteral*>(arg.get())) {
                continue;
            }
            if (auto setVar = dynamic_cast<const VariableRef*>(arg.get())) {
                auto setSym = symTable_.lookupVariable(setVar->name());
                if (setSym && setSym->isSet) {
                    continue;
                }
            }
            checkExpr(arg.get());
        }
        return;
    }

    if (auto varDecl = dynamic_cast<const VarDeclStmt*>(stmt)) {
        checkExpr(varDecl->initExpr());

        VariableSymbol sym{
            varDecl->name(),
            varDecl->typeName(),
            varDecl->location(),
            varDecl->isConst(),
            /*isArray=*/false,
            0
        };
        if (!symTable_.defineVariable(sym)) {
            diag_.error(varDecl->location(),
                        "Redefinition of variable '" + varDecl->name() + "' in current scope");
        }
        return;
    }

    if (auto arrDecl = dynamic_cast<const ArrayDeclStmt*>(stmt)) {
        if (arrDecl->elements().empty()) {
            diag_.error(arrDecl->location(), "Array '" + arrDecl->name() + "' cannot be empty");
        }
        for (const auto& elem : arrDecl->elements()) {
            checkExpr(elem.get());
        }
        VariableSymbol sym{
            arrDecl->name(),
            "Int[]",
            arrDecl->location(),
            /*isConst=*/false,
            /*isArray=*/true,
            arrDecl->elements().size()
        };
        if (!symTable_.defineVariable(sym)) {
            diag_.error(arrDecl->location(),
                        "Redefinition of array '" + arrDecl->name() + "' in current scope");
        }
        return;
    }

    if (auto setDecl = dynamic_cast<const SetDeclStmt*>(stmt)) {
        for (const auto& elem : setDecl->elements()) {
            checkExpr(elem.get());
        }
        VariableSymbol sym{
            setDecl->name(),
            "Set",
            setDecl->location(),
            /*isConst=*/false,
            /*isArray=*/false,
            0,
            /*isSet=*/true
        };
        if (!symTable_.defineVariable(sym)) {
            diag_.error(setDecl->location(),
                        "Redefinition of set '" + setDecl->name() + "' in current scope");
        }
        return;
    }

    if (auto dictDecl = dynamic_cast<const DictDeclStmt*>(stmt)) {
        for (size_t i = 0; i < dictDecl->keys().size(); ++i) {
            checkExpr(dictDecl->keys()[i].get());
            checkExpr(dictDecl->values()[i].get());
        }
        VariableSymbol sym{
            dictDecl->name(),
            "Dict",
            dictDecl->location(),
            /*isConst=*/false,
            /*isArray=*/false,
            0,
            /*isSet=*/true,
            /*isDict=*/true
        };
        if (!symTable_.defineVariable(sym)) {
            diag_.error(dictDecl->location(),
                        "Redefinition of dictionary '" + dictDecl->name() + "' in current scope");
        }
        return;
    }

    if (auto forEach = dynamic_cast<const ForEachStmt*>(stmt)) {
        auto setSym = symTable_.lookupVariable(forEach->setName());
        if (!setSym) {
            diag_.error(forEach->location(), "Iterating over undefined set '" + forEach->setName() + "'");
        } else if (!setSym->isSet) {
            diag_.error(forEach->location(),
                        "'∀ ... ∈' requires a set, dictionary, or range (a..b), but '" + forEach->setName() + "' is not a set/dictionary");
        }
        symTable_.enterScope();
        VariableSymbol loopVar{forEach->varName(), "Int", forEach->location(), /*isConst=*/true, /*isArray=*/false, 0};
        symTable_.defineVariable(loopVar);
        ++loopDepth_;
        checkBlock(forEach->body(), /*createScope=*/false);
        --loopDepth_;
        symTable_.exitScope();
        return;
    }

    if (auto assignStmt = dynamic_cast<const AssignStmt*>(stmt)) {
        auto sym = symTable_.lookupVariable(assignStmt->targetName());
        if (sym && sym->isDict) {
            diag_.error(assignStmt->location(),
                        "Dictionary '" + assignStmt->targetName() +
                        "' can only be modified with '◈[key] ← value'");
            return;
        }
        if (sym && sym->isSet) {
            
            const auto* bin = dynamic_cast<const BinaryExpr*>(assignStmt->valueExpr());
            const auto* self = bin ? dynamic_cast<const VariableRef*>(bin->lhs()) : nullptr;
            if (!bin || (bin->op() != BinaryOp::Add && bin->op() != BinaryOp::Sub) ||
                !self || self->name() != assignStmt->targetName()) {
                diag_.error(assignStmt->location(),
                            "Set '" + assignStmt->targetName() +
                            "' can only be modified with '+←' / '-←' (add / remove an element)");
            } else {
                checkExpr(bin->rhs());
            }
            return;
        }
        if (!sym) {
            diag_.error(assignStmt->location(),
                        "Assignment to undefined variable '" + assignStmt->targetName() +
                        "' (use '" + assignStmt->targetName() + " ≔ ...' to declare it)");
        } else if (sym->isConst) {
            diag_.error(assignStmt->location(),
                        "Cannot reassign constant '" + assignStmt->targetName() + "' (declared with '≡')");
        } else if (sym->isArray) {
            diag_.error(assignStmt->location(),
                        "Cannot assign scalar value directly to array '" + assignStmt->targetName() + "'");
        }
        checkExpr(assignStmt->valueExpr());
        return;
    }

    if (auto idxAssign = dynamic_cast<const IndexAssignStmt*>(stmt)) {
        auto sym = symTable_.lookupVariable(idxAssign->arrayName());
        if (!sym) {
            diag_.error(idxAssign->location(),
                        "Indexing undefined array '" + idxAssign->arrayName() + "'");
        } else if (!sym->isArray && !sym->isDict) {
            diag_.error(idxAssign->location(),
                        "Cannot index non-array variable '" + idxAssign->arrayName() + "'");
        } else if (auto idxLit = !sym->isDict ? dynamic_cast<const IntegerLiteral*>(idxAssign->indexExpr()) : nullptr) {
            if (idxLit->value() < 0 || static_cast<size_t>(idxLit->value()) >= sym->arraySize) {
                diag_.error(idxAssign->location(),
                            "Array index " + std::to_string(idxLit->value()) +
                            " out of bounds for '" + idxAssign->arrayName() +
                            "' (size " + std::to_string(sym->arraySize) + ")");
            }
        }
        checkExpr(idxAssign->indexExpr());
        checkExpr(idxAssign->valueExpr());
        return;
    }

    if (auto swapStmt = dynamic_cast<const SwapStmt*>(stmt)) {
        auto checkTarget = [&](const SwapTarget& target) {
            auto sym = symTable_.lookupVariable(target.name);
            if (!sym) {
                diag_.error(target.loc, "Swap target '" + target.name + "' is undefined");
                return;
            }
            if (sym->isConst) {
                diag_.error(target.loc, "Cannot swap constant '" + target.name + "'");
            }
            if (sym->isSet) {
                diag_.error(target.loc, "Cannot swap set '" + target.name + "'");
                return;
            }
            if (target.indexExpr) {
                if (!sym->isArray) {
                    diag_.error(target.loc, "Cannot index non-array variable '" + target.name + "' in swap");
                }
                checkExpr(target.indexExpr.get());
            } else if (sym->isArray) {
                diag_.error(target.loc, "Cannot swap entire array '" + target.name + "' without index");
            }
        };
        checkTarget(swapStmt->lhs());
        checkTarget(swapStmt->rhs());
        return;
    }

    if (auto ifStmt = dynamic_cast<const IfStmt*>(stmt)) {
        checkExpr(ifStmt->cond());
        checkBlock(ifStmt->thenBlock(), /*createScope=*/true);
        if (ifStmt->elseBranch()) {
            checkStmt(ifStmt->elseBranch());
        }
        return;
    }

    if (auto whileStmt = dynamic_cast<const WhileStmt*>(stmt)) {
        checkExpr(whileStmt->cond());
        ++loopDepth_;
        checkBlock(whileStmt->body(), /*createScope=*/true);
        --loopDepth_;
        return;
    }

    if (auto forStmt = dynamic_cast<const ForRangeStmt*>(stmt)) {
        checkExpr(forStmt->startExpr());
        checkExpr(forStmt->endExpr());
        symTable_.enterScope();
        VariableSymbol loopVar{forStmt->varName(), "Int", forStmt->location(), /*isConst=*/true, /*isArray=*/false, 0};
        symTable_.defineVariable(loopVar);
        ++loopDepth_;
        checkBlock(forStmt->body(), /*createScope=*/false);
        --loopDepth_;
        symTable_.exitScope();
        return;
    }

    if (auto brk = dynamic_cast<const BreakStmt*>(stmt)) {
        if (loopDepth_ <= 0) {
            diag_.error(brk->location(), "'⇥' (break) statement not within a loop");
        }
        return;
    }

    if (auto cont = dynamic_cast<const ContinueStmt*>(stmt)) {
        if (loopDepth_ <= 0) {
            diag_.error(cont->location(), "'↩' (continue) statement not within a loop");
        }
        return;
    }

    diag_.error(stmt->location(), "Unknown statement type in semantic analysis");
}

void SemanticAnalyzer::checkExpr(const Expr* expr) {
    if (!expr) return;

    if (auto lit = dynamic_cast<const IntegerLiteral*>(expr)) {
        (void)lit;
        return;
    }

    if (auto blit = dynamic_cast<const BoolLiteral*>(expr)) {
        (void)blit;
        return;
    }

    if (auto strLit = dynamic_cast<const StringLiteral*>(expr)) {
        diag_.error(strLit->location(), "String literal is only allowed inside '✎' (print)");
        return;
    }

    if (auto var = dynamic_cast<const VariableRef*>(expr)) {
        auto sym = symTable_.lookupVariable(var->name());
        if (!sym) {
            diag_.error(var->location(), "Undefined identifier '" + var->name() + "' in function '" + currentFunctionName_ + "'");
        } else if (sym->isArray) {
            diag_.error(var->location(), "Array '" + var->name() + "' cannot be used as a scalar value (use '" + var->name() + "[○]')");
        } else if (sym->isSet) {
            diag_.error(var->location(), "Set/Dict '" + var->name() + "' cannot be used as a scalar value (use '● ∈ " + var->name() + "', '#(" + var->name() + ")' or '✎ " + var->name() + "')");
        }
        return;
    }

    if (auto inExpr = dynamic_cast<const InExpr*>(expr)) {
        auto setSym = symTable_.lookupVariable(inExpr->setName());
        if (!setSym) {
            diag_.error(inExpr->location(), "Undefined set/dictionary '" + inExpr->setName() + "' in '∈' expression");
        } else if (!setSym->isSet) {
            diag_.error(inExpr->location(), "'∈' requires a set or dictionary, but '" + inExpr->setName() + "' is not a set/dictionary");
        }
        checkExpr(inExpr->elem());
        return;
    }

    if (auto idxExpr = dynamic_cast<const IndexExpr*>(expr)) {
        auto sym = symTable_.lookupVariable(idxExpr->arrayName());
        if (!sym) {
            diag_.error(idxExpr->location(), "Indexing undefined array '" + idxExpr->arrayName() + "'");
        } else if (!sym->isArray && !sym->isDict) {
            diag_.error(idxExpr->location(), "Cannot index non-array variable '" + idxExpr->arrayName() + "'");
        } else if (auto idxLit = !sym->isDict ? dynamic_cast<const IntegerLiteral*>(idxExpr->indexExpr()) : nullptr) {
            if (idxLit->value() < 0 || static_cast<size_t>(idxLit->value()) >= sym->arraySize) {
                diag_.error(idxExpr->location(),
                            "Array index " + std::to_string(idxLit->value()) +
                            " out of bounds for '" + idxExpr->arrayName() +
                            "' (size " + std::to_string(sym->arraySize) + ")");
            }
        }
        checkExpr(idxExpr->indexExpr());
        return;
    }

    if (auto unary = dynamic_cast<const UnaryExpr*>(expr)) {
        checkExpr(unary->operand());
        return;
    }

    if (auto bin = dynamic_cast<const BinaryExpr*>(expr)) {
        checkExpr(bin->lhs());
        checkExpr(bin->rhs());

        if (bin->op() == BinaryOp::Div || bin->op() == BinaryOp::Mod) {
            if (auto rLit = dynamic_cast<const IntegerLiteral*>(bin->rhs())) {
                if (rLit->value() == 0) {
                    diag_.error(bin->location(),
                                bin->op() == BinaryOp::Div
                                    ? "Division by constant zero detected"
                                    : "Modulo by constant zero detected");
                }
            }
        }
        return;
    }

    if (auto call = dynamic_cast<const CallExpr*>(expr)) {
        auto funcSym = symTable_.lookupFunction(call->callee());
        //  # (len) / ∑ (sum) / μ (avg)（ array / set / dict）
        if (!funcSym && (call->callee() == "#" || call->callee() == "\xe2\x88\x91" || call->callee() == "\xce\xbc")) {
            const std::string& name = call->callee();
            const VariableRef* target = call->args().size() == 1
                ? dynamic_cast<const VariableRef*>(call->args()[0].get())
                : nullptr;
            auto targetSym = target ? symTable_.lookupVariable(target->name()) : std::nullopt;
            if (!target) {
                diag_.error(call->location(), "'" + name + "' expects exactly one array, set, or dictionary variable");
            } else if (!targetSym) {
                diag_.error(call->location(), "Undefined identifier '" + target->name() + "' in '" + name + "(...)'");
            } else if (!targetSym->isSet && !targetSym->isArray) {
                diag_.error(call->location(), "'" + name + "(...)' requires an array, set, or dictionary, but '" + target->name() + "' is scalar");
            }
            return;
        }
        if (!funcSym) {
            diag_.error(call->location(), "Call to undefined function '" + call->callee() + "'");
            return;
        }

        if (call->args().size() != funcSym->paramTypes.size()) {
            diag_.error(call->location(), "Function '" + call->callee() + "' expects " +
                        std::to_string(funcSym->paramTypes.size()) + " argument(s), but " +
                        std::to_string(call->args().size()) + " were provided");
        }

        for (const auto& arg : call->args()) {
            checkExpr(arg.get());
        }
        return;
    }

    diag_.error(expr->location(), "Unknown expression type in semantic analysis");
}

} // namespace minifun
