#include "diagnostic.hpp"
#include <iostream>

namespace minifun {

void DiagnosticEngine::report(const SourceLocation& loc, DiagnosticLevel level, const std::string& msg) {
    diagnostics_.push_back({loc, level, msg});

    if (level == DiagnosticLevel::Error) {
        errorCount_++;
    } else if (level == DiagnosticLevel::Warning) {
        warningCount_++;
    }

    if (!loc.filename.empty()) {
        std::cerr << loc.filename << ":" << loc.line << ":" << loc.column << ": ";
    } else {
        std::cerr << loc.line << ":" << loc.column << ": ";
    }

    switch (level) {
        case DiagnosticLevel::Error:
            std::cerr << "\033[1;31merror:\033[0m ";
            break;
        case DiagnosticLevel::Warning:
            std::cerr << "\033[1;35mwarning:\033[0m ";
            break;
        case DiagnosticLevel::Note:
            std::cerr << "\033[1;36mnote:\033[0m ";
            break;
    }

    std::cerr << msg << "\n";
}

void DiagnosticEngine::error(const SourceLocation& loc, const std::string& msg) {
    report(loc, DiagnosticLevel::Error, msg);
}

void DiagnosticEngine::warning(const SourceLocation& loc, const std::string& msg) {
    report(loc, DiagnosticLevel::Warning, msg);
}

void DiagnosticEngine::note(const SourceLocation& loc, const std::string& msg) {
    report(loc, DiagnosticLevel::Note, msg);
}

} // namespace minifun
