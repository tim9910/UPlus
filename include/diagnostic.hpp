#pragma once

#include <string>
#include <iostream>
#include <vector>

namespace minifun {

/// 表示原始程式碼中的位置（行號、列號與檔案名稱）
struct SourceLocation {
    std::string filename;
    int line{1};
    int column{1};

    SourceLocation() = default;
    SourceLocation(std::string file, int l, int c)
        : filename(std::move(file)), line(l), column(c) {}
};

/// 訊息等級
enum class DiagnosticLevel {
    Note,
    Warning,
    Error
};

/// 訊息結構
struct DiagnosticMessage {
    SourceLocation loc;
    DiagnosticLevel level;
    std::string message;
};

class DiagnosticEngine {
public:
    DiagnosticEngine() = default;

    void report(const SourceLocation& loc, DiagnosticLevel level, const std::string& msg);
    void error(const SourceLocation& loc, const std::string& msg);
    void warning(const SourceLocation& loc, const std::string& msg);
    void note(const SourceLocation& loc, const std::string& msg);

    bool hasErrors() const { return errorCount_ > 0; }
    size_t errorCount() const { return errorCount_; }
    size_t warningCount() const { return warningCount_; }

    const std::vector<DiagnosticMessage>& diagnostics() const { return diagnostics_; }

    void clear() {
        diagnostics_.clear();
        errorCount_ = 0;
        warningCount_ = 0;
    }

private:
    std::vector<DiagnosticMessage> diagnostics_;
    size_t errorCount_{0};
    size_t warningCount_{0};
};

} // namespace minifun
