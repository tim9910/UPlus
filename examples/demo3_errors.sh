#!/usr/bin/env bash
set -u
echo "[Error 1/4 · Compile-Time] Unknown Char  (demo3_lexer_error.Uplus)"
bash examples/run.sh examples/demo3_lexer_error.Uplus
echo ""
echo "[Error 2/4 · Compile-Time] Bad Syntax  (demo3_syntax_error.Uplus)"
bash examples/run.sh examples/demo3_syntax_error.Uplus
echo ""
echo "[Error 3/4 · Runtime] Array Bounds Check  (demo3_runtime_error.Uplus)"
bash examples/run.sh examples/demo3_runtime_error.Uplus
echo ""
echo "[Error 4/4 · Runtime] Division by Zero  (demo3_runtime_div0.Uplus)"
bash examples/run.sh examples/demo3_runtime_div0.Uplus