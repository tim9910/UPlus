#include "diagnostic.hpp"
#include "ast.hpp"
#include "semantic.hpp"
#include "llvm_codegen.hpp"

#include <fstream>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace {

void printBanner(const std::string& title) {
    std::cout << "\n==================================================================\n"
              << " " << title << "\n"
              << "==================================================================\n";
}

void printSource(const std::string& path) {
    std::ifstream in(path);
    std::string line;
    int no = 1;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::cout << std::setw(4) << no++ << " | " << line << "\n";
    }
}

std::string deriveStagePath(const std::string& llPath, const std::string& ext) {
    if (llPath.size() >= 3 && llPath.compare(llPath.size() - 3, 3, ".ll") == 0) {
        return llPath.substr(0, llPath.size() - 3) + ext;
    }
    return llPath + ext;
}

} // namespace

void printVersion() {
    std::cout << "U+ (UPlus) Compiler v1.0.0 (Pure Unicode Symbolic LLVM Compiler)\n"
              << "CS321B Compiler Design Term Project\n";
}

void printUsage(const char* progName) {
    std::cout << "Usage: " << progName << " [options] <source.Uplus>\n"
              << "\nOptions:\n"
              << "  -h, --help        Show this help message\n"
              << "  -v, --version     Display compiler version\n"
              << "  --dump-tokens     Lexer stage: print the token stream\n"
              << "  --dump-ast        Parse and dump AST structure\n"
              << "  --stages          Show every compiler stage (source, tokens, AST, semantic, LLVM IR)\n"
              << "  --no-source       Skip printing Stage 0 source listing under --stages\n"
              << "  --check           Run parsing and semantic analysis without code generation\n"
              << "  --emit-llvm       Generate LLVM IR (.ll file)\n"
              << "  -o <file>         Specify output file name (default: output.ll)\n";
}

int main(int argc, char* argv[]) {
    if (argc < 2) {
        printUsage(argv[0]);
        return 1;
    }

    std::string inputFile;
    std::string outputFile = "output.ll";
    bool dumpAST = false;
    bool dumpTokens = false;
    bool stages = false;
    bool noSource = false;
    bool checkOnly = false;
    bool emitLLVM = false;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "-h" || arg == "--help") {
            printUsage(argv[0]);
            return 0;
        } else if (arg == "-v" || arg == "--version") {
            printVersion();
            return 0;
        } else if (arg == "--dump-tokens") {
            dumpTokens = true;
        } else if (arg == "--stages") {
            stages = true;
            dumpTokens = true;
            dumpAST = true;
        } else if (arg == "--no-source") {
            noSource = true;
        } else if (arg == "--dump-ast") {
            dumpAST = true;
        } else if (arg == "--check") {
            checkOnly = true;
        } else if (arg == "--emit-llvm") {
            emitLLVM = true;
        } else if (arg == "-o") {
            if (i + 1 < argc) {
                outputFile = argv[++i];
            } else {
                std::cerr << "error: -o requires a filename argument\n";
                return 1;
            }
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "error: unknown command line option '" << arg << "'\n";
            printUsage(argv[0]);
            return 1;
        } else {
            inputFile = arg;
        }
    }

    if (inputFile.empty()) {
        std::cerr << "error: no input file specified\n";
        return 1;
    }

    minifun::DiagnosticEngine diag;

    if (stages && !noSource) {
        printBanner("[Stage 0] U+ Source: " + inputFile);
        printSource(inputFile);
    }

    // 1. 詞法分析 (Lexer)
    if (stages) {
        std::ostringstream tokBuf;
        int n = minifun::dumpTokens(inputFile, tokBuf);
        if (n < 0) {
            std::cerr << "error: cannot open input file: " << inputFile << "\n";
            return 1;
        }
        std::string fullTokens = tokBuf.str();
        std::string tokFile = deriveStagePath(outputFile, ".tokens");
        if (checkOnly) {
            printBanner("[Stage 1] Flex Lexer (src/lexer.l): source -> tokens");
        } else {
            printBanner("[Stage 1] Flex Lexer (src/lexer.l) -> " + tokFile);
            std::ofstream tokOut(tokFile);
            if (!tokOut) {
                std::cerr << "error: could not open token output file: " << tokFile << "\n";
                return 1;
            }
            tokOut << fullTokens;
        }
        std::istringstream tokIn(fullTokens);
        std::string line;
        int lineIdx = 0;
        while (std::getline(tokIn, line) && lineIdx <= 10) {
            std::cout << line << "\n";
            ++lineIdx;
        }
        if (n > 10) {
            std::cout << "  ... (showing first 10 of " << n << " tokens)\n";
        }
        std::cout << "  Total: " << n << " tokens";
        if (!checkOnly) {
            std::cout << "  (see full tokens in " << tokFile << ")";
        }
        std::cout << "\n";
    } else if (dumpTokens) {
        int n = minifun::dumpTokens(inputFile, std::cout);
        if (n < 0) {
            std::cerr << "error: cannot open input file: " << inputFile << "\n";
            return 1;
        }
        std::cout << "  -- " << n << " tokens\n";
    }

    // 2. 語法解析 (Parsing)
    auto program = minifun::parseFile(inputFile, diag);
    if (!program || diag.hasErrors()) {
        std::cerr << "Compilation aborted due to parsing errors.\n";
        return 1;
    }

    // 3. Dump AST
    if (stages) {
        if (checkOnly) {
            printBanner("[Stage 2] Bison Parser & AST (src/parser.y, src/ast.cpp)");
            std::cout << "AST constructed successfully.\n";
        } else {
            std::string astFile = deriveStagePath(outputFile, ".ast");
            printBanner("[Stage 2] Bison Parser & AST (src/parser.y, src/ast.cpp) -> " + astFile);
            std::ofstream astOut(astFile);
            if (!astOut) {
                std::cerr << "error: could not open AST output file: " << astFile << "\n";
                return 1;
            }
            program->dump(astOut);
            std::cout << "Successfully generated AST to " << astFile << "\n";
        }
    } else if (dumpAST) {
        std::cout << "=== U+ AST Dump ===\n";
        program->dump(std::cout);
    }

    // 4. 語意分析 (Semantic Analysis)
    minifun::SemanticAnalyzer analyzer(diag);
    if (!analyzer.analyze(*program) || diag.hasErrors()) {
        std::cerr << "Compilation aborted due to semantic errors.\n";
        return 1;
    }

    if (stages) {
        printBanner("[Stage 3] Semantic Analyzer & Symbol Table (src/semantic.cpp)");
        for (const auto& fn : program->functions()) {
            if (fn->name() == "main") {
                std::cout << "  ▶ (main)  OK\n";
            } else {
                std::cout << "  ƒ " << fn->name() << "(" << fn->params().size() << " params)  OK\n";
            }
        }
        std::cout << "  All semantic checks passed.\n";
    }

    if (checkOnly) {
        std::cout << "Semantic checks passed successfully.\n";
        return 0;
    }

    // 5. LLVM IR 程式碼產生 (LLVM IR Codegen)
    minifun::LLVMCodegen codegen(inputFile, diag);
    if (!codegen.generate(*program) || diag.hasErrors()) {
        std::cerr << "Compilation aborted due to LLVM code generation errors.\n";
        return 1;
    }

    // 6. 輸出 LLVM IR (.ll)
    if (emitLLVM || !outputFile.empty()) {
        if (!codegen.emitLLVMIR(outputFile)) {
            return 1;
        }
        if (stages) {
            printBanner("[Stage 4] LLVM IR Generator & Verifier (src/llvm_codegen.cpp) -> " + outputFile);
        }
        std::cout << "Successfully generated LLVM IR to " << outputFile << "\n";
    }

    return 0;
}
