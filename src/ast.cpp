#include "ast.hpp"
#include <iostream>

// Flex / Bison 宣告
extern FILE* yyin;
extern int yyparse(minifun::Program** out_program, minifun::DiagnosticEngine* diag);
extern void uplus_reset_lexer();
extern int uplus_dump_tokens(FILE* fp, std::ostream& os);
struct yy_buffer_state;
extern yy_buffer_state* yy_scan_string(const char* str);
extern void yy_delete_buffer(yy_buffer_state* buffer);

namespace minifun {

std::string unaryOpToString(UnaryOp op) {
    switch (op) {
        case UnaryOp::Neg: return "-";
        case UnaryOp::Not: return "¬";
    }
    return "?";
}

std::string binaryOpToString(BinaryOp op) {
    switch (op) {
        case BinaryOp::Add: return "+";
        case BinaryOp::Sub: return "-";
        case BinaryOp::Mul: return "×";
        case BinaryOp::Div: return "÷";
        case BinaryOp::Mod: return "%";
        case BinaryOp::Eq:  return "=";
        case BinaryOp::Neq: return "≠";
        case BinaryOp::Lt:  return "<";
        case BinaryOp::Le:  return "≤";
        case BinaryOp::Gt:  return ">";
        case BinaryOp::Ge:  return "≥";
        case BinaryOp::And: return "∧";
        case BinaryOp::Or:  return "∨";
    }
    return "?";
}

static void printIndent(std::ostream& os, int indent) {
    for (int i = 0; i < indent; ++i) {
        os << "  ";
    }
}

void IntegerLiteral::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "IntegerLiteral(" << value_ << ")\n";
}

void BoolLiteral::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "BoolLiteral(" << (value_ ? "⊤" : "⊥") << ")\n";
}

void StringLiteral::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "StringLiteral(\"" << value_ << "\")\n";
}

void VariableRef::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "VariableRef(" << name_ << ")\n";
}

void UnaryExpr::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "UnaryExpr(" << unaryOpToString(op_) << ")\n";
    if (operand_) operand_->dump(os, indent + 1);
}

void BinaryExpr::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "BinaryExpr(" << binaryOpToString(op_) << ")\n";
    if (lhs_) lhs_->dump(os, indent + 1);
    if (rhs_) rhs_->dump(os, indent + 1);
}

void CallExpr::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "CallExpr(" << callee_ << ")\n";
    for (const auto& arg : args_) {
        arg->dump(os, indent + 1);
    }
}

void IndexExpr::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "IndexExpr(" << arrayName_ << ")\n";
    if (indexExpr_) indexExpr_->dump(os, indent + 1);
}

void BlockStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "BlockStmt\n";
    for (const auto& stmt : stmts_) {
        if (stmt) stmt->dump(os, indent + 1);
    }
}

void ExprStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "ExprStmt\n";
    if (expr_) expr_->dump(os, indent + 1);
}

void ReturnStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "ReturnStmt\n";
    if (value_) value_->dump(os, indent + 1);
}

void PrintStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "PrintStmt\n";
    for (const auto& arg : args_) {
        if (arg) arg->dump(os, indent + 1);
    }
}

void VarDeclStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << (isConst_ ? "ConstDeclStmt(" : "VarDeclStmt(")
       << name_ << ": " << typeName_ << ")\n";
    if (initExpr_) initExpr_->dump(os, indent + 1);
}

void AssignStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "AssignStmt(" << targetName_ << ")\n";
    if (valueExpr_) valueExpr_->dump(os, indent + 1);
}

void IfStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "IfStmt\n";
    printIndent(os, indent + 1);
    os << "Condition:\n";
    if (cond_) cond_->dump(os, indent + 2);
    printIndent(os, indent + 1);
    os << "Then:\n";
    if (thenBlock_) thenBlock_->dump(os, indent + 2);
    if (elseBranch_) {
        printIndent(os, indent + 1);
        os << "Else:\n";
        elseBranch_->dump(os, indent + 2);
    }
}

void WhileStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "WhileStmt\n";
    printIndent(os, indent + 1);
    os << "Condition:\n";
    if (cond_) cond_->dump(os, indent + 2);
    printIndent(os, indent + 1);
    os << "Body:\n";
    if (body_) body_->dump(os, indent + 2);
}

void ForRangeStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "ForRangeStmt(" << varName_ << (inclusive_ ? " ∈ ..=" : " ∈ ..") << ")\n";
    printIndent(os, indent + 1);
    os << "Start:\n";
    if (startExpr_) startExpr_->dump(os, indent + 2);
    printIndent(os, indent + 1);
    os << "End:\n";
    if (endExpr_) endExpr_->dump(os, indent + 2);
    printIndent(os, indent + 1);
    os << "Body:\n";
    if (body_) body_->dump(os, indent + 2);
}

void BreakStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "BreakStmt\n";
}

void ContinueStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "ContinueStmt\n";
}

void ArrayDeclStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "ArrayDeclStmt(" << name_ << "[" << elements_.size() << "])\n";
    for (const auto& elem : elements_) {
        if (elem) elem->dump(os, indent + 1);
    }
}

void InExpr::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "InExpr(" << setName_ << ")\n";
    if (elem_) elem_->dump(os, indent + 1);
}

void SetDeclStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "SetDeclStmt(" << name_ << "{" << elements_.size() << "})\n";
    for (const auto& elem : elements_) {
        if (elem) elem->dump(os, indent + 1);
    }
}

void DictDeclStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "DictDeclStmt(" << name_ << "{" << keys_.size() << "})\n";
    for (size_t i = 0; i < keys_.size(); ++i) {
        printIndent(os, indent + 1);
        os << "Pair:\n";
        if (keys_[i]) keys_[i]->dump(os, indent + 2);
        if (values_[i]) values_[i]->dump(os, indent + 2);
    }
}

void ForEachStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "ForEachStmt(" << varName_ << " ∈ " << setName_ << ")\n";
    if (body_) body_->dump(os, indent + 1);
}

void IndexAssignStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "IndexAssignStmt(" << arrayName_ << ")\n";
    printIndent(os, indent + 1);
    os << "Index:\n";
    if (indexExpr_) indexExpr_->dump(os, indent + 2);
    printIndent(os, indent + 1);
    os << "Value:\n";
    if (valueExpr_) valueExpr_->dump(os, indent + 2);
}

void SwapStmt::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "SwapStmt\n";
    printIndent(os, indent + 1);
    os << "LHS(" << lhs_.name << (lhs_.indexExpr ? "[]" : "") << ")\n";
    if (lhs_.indexExpr) lhs_.indexExpr->dump(os, indent + 2);
    printIndent(os, indent + 1);
    os << "RHS(" << rhs_.name << (rhs_.indexExpr ? "[]" : "") << ")\n";
    if (rhs_.indexExpr) rhs_.indexExpr->dump(os, indent + 2);
}

void FunctionDecl::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "FunctionDecl(name: " << name_ << ", return: " << returnType_ << ")\n";
    printIndent(os, indent + 1);
    os << "Parameters:\n";
    for (const auto& param : params_) {
        printIndent(os, indent + 2);
        os << param.name << ": " << param.typeName << "\n";
    }
    printIndent(os, indent + 1);
    os << "Body:\n";
    if (body_) {
        body_->dump(os, indent + 2);
    } else if (bodyBlock_) {
        bodyBlock_->dump(os, indent + 2);
    }
}

void Program::dump(std::ostream& os, int indent) const {
    printIndent(os, indent);
    os << "Program\n";
    for (const auto& func : functions_) {
        func->dump(os, indent + 1);
    }
}

int dumpTokens(const std::string& filename, std::ostream& os) {
    FILE* fp = std::fopen(filename.c_str(), "r");
    if (!fp) return -1;
    int n = uplus_dump_tokens(fp, os);
    std::fclose(fp);
    return n;
}

std::unique_ptr<Program> parseFile(const std::string& filename, DiagnosticEngine& diag) {
    FILE* fp = std::fopen(filename.c_str(), "r");
    if (!fp) {
        diag.error(SourceLocation(filename, 0, 0), "Cannot open input file: " + filename);
        return nullptr;
    }

    uplus_reset_lexer();
    yyin = fp;
    Program* program = nullptr;
    int res = yyparse(&program, &diag);
    std::fclose(fp);

    if (res != 0 || !program) {
        delete program;
        return nullptr;
    }

    return std::unique_ptr<Program>(program);
}

std::unique_ptr<Program> parseString(const std::string& source, const std::string& filename, DiagnosticEngine& diag) {
    (void)filename;
    uplus_reset_lexer();
    yy_buffer_state* buffer = yy_scan_string(source.c_str());
    Program* program = nullptr;
    int res = yyparse(&program, &diag);
    yy_delete_buffer(buffer);

    if (res != 0 || !program) {
        delete program;
        return nullptr;
    }

    return std::unique_ptr<Program>(program);
}

} // namespace minifun
