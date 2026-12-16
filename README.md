# U+ (UPlus)

元智大學資工系 CS321B 編譯程式概論期末專案。

U+（副檔名 `.Uplus`）是一個把英文關鍵字跟變數名稱全部換成Unicode符號的編譯式語言，名字取自Unicode前綴`U+`。原始碼經由Flex、Bison和C++前端分析後，透過LLVM編譯成原生執行檔。

## 目錄結構

```text
UPlus/
├── src/            # Lexer、Parser、AST、語意分析、LLVM Codegen 與主程式
├── include/        # 標頭檔
├── examples/       # Demo 範例（.Uplus）與執行腳本
└── build/cmake/    # CMake 建置輸出與 uplus 執行檔

```

## 編譯流程


.Uplus 原始碼 -> Flex (Lexer) -> Bison (Parser / AST) -> Semantic Check -> LLVM IR (.ll) -> clang -> 執行檔


- **Lexer (`src/lexer.l`)**：辨識 Unicode 符號跟幾何圖形變數，遇到英文或不認識的字元直接報錯。
- **Parser & AST (`src/parser.y`, `src/ast.cpp`)**：檢查語法並建立 AST。
- **Semantic (`src/semantic.cpp`, `src/symbol_table.cpp`)**：檢查變數有沒有宣告、常數有沒有被改到、迴圈控制合不合理；錯誤由 `src/diagnostic.cpp` 印出行號。
- **Codegen (`src/llvm_codegen.cpp`)**：用 LLVM 21 產生 `.ll`，順便把陣列越界、除以零檢查和 Set / Dict 功能包進去，最後交給 `clang` 編成執行檔。

## 語法速查

| 項目 | 符號 | 寫法範例 | 說明 |
| :--- | :--- | :--- | :--- |
| 變數與型別 | `● ○ ▲ △ □ ◇ ◆ ★ ◈ …`<br>`≔` `≡` `: ℤ` `: ℬ`<br>`←` `+← -← ×← ÷←` `⇄` | `● : ℤ ≔ 12 ; ★ ≡ 10`<br>`● ← 5 ; ● +← 1`<br>`● ⇄ ○` | 幾何符號當變數名；`≔` 宣告變數、`≡` 宣告常數、`⇄` 交換 |
| 函式與輸出 | `ƒ` `⇒` `▶` `→` `∎`<br>`✎`、`//`、`/* */` | `ƒ △(●) ⇒ ● × 2`<br>`▶ { ✎ "x =", ● ; → 0 } ∎` | `ƒ` 定義函式、`▶` 是main入口、`✎` 印出（布林值自動印 `TRUE`/`FALSE`） |
| 運算與邏輯 | `+ - × ÷ %`<br>`= ≠ < ≤ > ≥`<br>`∧` `∨` `¬`、`⊤` `⊥` | `● × 2 + ▲ ÷ 3 - ○ % 2`<br>`▲ ≥ ★ ∧ ¬(● = 0)` | 整數四則與取餘（含除零檢查），搭配數學邏輯符號 |
| 條件與迴圈 | `?` `⇒` `✕`<br>`∀..∈`、`↻`、`⇥`、`↩` | `▲ ≥ 5 ? ⇒ ... ✕ ...`<br>`∀ ○ ∈ 1..=5 { ... }` | `? ⇒ ✕` 做 if-else；支援for、while、break/continue |
| 資料結構 | `[...]`、`∅ / {}`、`{k: v}`<br>`∈` `∉` | `□ ≔ [4, 2, 6]`<br>`◇ ≔ {3, 1, 3} ; ◇ +← 5`<br>`◈ ≔ {1: 10} ; ◈[2] ← 20` | Array、自動去除重覆Set、整數 Dictionary，皆可用 `∈`/`∉` 查詢 |
| 集合運算與管線 | `#()` `∑()` `μ()`、`▷` | `#(□), ∑(□), μ(□)`<br>`5 ▷ ★₁() ▷ ★₂(3)` | 算長度、總和、平均；`▷` 由左往右串接函式呼叫(Chain）|


## 建置與執行（WSL2 Ubuntu）

環境需求：CMake (>= 3.20)、GCC (C++17)、Flex 2.6+、Bison 3.0+、LLVM 21。

```bash
cmake -S . -B build/cmake
cmake --build build/cmake --target uplus
```

執行檔會產在 `build/cmake/uplus`。

### Demo

```bash
# Demo 1：基礎語法
bash examples/run.sh examples/demo1_basic.Uplus

# Demo 2：進階與創意功能（Array/Swap、Set、Dict、Chain）
bash examples/run.sh examples/demo2_advanced.Uplus

# Demo 3：編譯期與執行期錯誤處理
bash examples/demo3_errors.sh
```