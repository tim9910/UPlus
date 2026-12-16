#include "llvm_codegen.hpp"
#include <llvm/Support/FileSystem.h>

namespace minifun {

LLVMCodegen::LLVMCodegen(const std::string& moduleName, DiagnosticEngine& diag)
    : diag_(diag),
      context_(),
      module_(std::make_unique<llvm::Module>(moduleName, context_)),
      builder_(context_) {}

void LLVMCodegen::pushScope() {
    scopeStack_.emplace_back();
}

void LLVMCodegen::popScope() {
    if (!scopeStack_.empty()) {
        scopeStack_.pop_back();
    }
}

const LLVMCodegen::LocalVarInfo* LLVMCodegen::lookupVar(const std::string& name) const {
    for (auto it = scopeStack_.rbegin(); it != scopeStack_.rend(); ++it) {
        auto found = it->find(name);
        if (found != it->end()) {
            return &found->second;
        }
    }
    return nullptr;
}

static std::string toHexBytes(const std::string& s) {
    static const char kHex[] = "0123456789abcdef";
    std::string out;
    out.reserve(s.size() * 2);
    for (unsigned char c : s) {
        out.push_back(kHex[(c >> 4) & 0x0F]);
        out.push_back(kHex[c & 0x0F]);
    }
    return out;
}

static bool isSafeAsciiIdent(const std::string& s) {
    if (s.empty()) return false;
    for (unsigned char c : s) {
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '.')) {
            return false;
        }
    }
    return true;
}

std::string LLVMCodegen::mangleFunctionName(const std::string& name) {
    if (name == "main") return "main";
    if (isSafeAsciiIdent(name)) return name;
    return "__sym_fn_" + toHexBytes(name);
}

std::string LLVMCodegen::sanitizeLLVMName(const std::string& name) {
    if (isSafeAsciiIdent(name)) return name;
    return "sym_" + toHexBytes(name);
}

llvm::AllocaInst* LLVMCodegen::createEntryBlockAlloca(llvm::Function* func,
                                                      const std::string& name,
                                                      llvm::Type* type) {
    llvm::IRBuilder<> tmpBuilder(&func->getEntryBlock(), func->getEntryBlock().begin());
    return tmpBuilder.CreateAlloca(type, nullptr, sanitizeLLVMName(name));
}

llvm::FunctionCallee LLVMCodegen::getPrintfFunction() {
    llvm::FunctionType* printfType = llvm::FunctionType::get(
        builder_.getInt32Ty(),
        {llvm::PointerType::getUnqual(context_)},
        /*isVarArg=*/true
    );
    return module_->getOrInsertFunction("printf", printfType);
}

// int __uplus_set_find(int* data, int n, int x)：回傳元素索引，找不到回傳 -1
llvm::Function* LLVMCodegen::getOrCreateSetFindHelper() {
    if (llvm::Function* existing = module_->getFunction("__uplus_set_find")) {
        return existing;
    }

    llvm::Type* ptrTy = llvm::PointerType::getUnqual(context_);
    llvm::Type* i32Ty = builder_.getInt32Ty();
    llvm::FunctionType* fnTy = llvm::FunctionType::get(i32Ty, {ptrTy, i32Ty, i32Ty}, false);
    llvm::Function* fn = llvm::Function::Create(
        fnTy, llvm::Function::InternalLinkage, "__uplus_set_find", module_.get());

    auto argIt = fn->arg_begin();
    llvm::Argument* dataArg = &(*argIt++);
    llvm::Argument* nArg = &(*argIt++);
    llvm::Argument* xArg = &(*argIt);
    dataArg->setName("data");
    nArg->setName("n");
    xArg->setName("x");

    llvm::IRBuilder<> fb(context_);
    llvm::BasicBlock* entryBB = llvm::BasicBlock::Create(context_, "entry", fn);
    llvm::BasicBlock* condBB = llvm::BasicBlock::Create(context_, "find.cond", fn);
    llvm::BasicBlock* bodyBB = llvm::BasicBlock::Create(context_, "find.body", fn);
    llvm::BasicBlock* stepBB = llvm::BasicBlock::Create(context_, "find.step", fn);
    llvm::BasicBlock* foundBB = llvm::BasicBlock::Create(context_, "find.found", fn);
    llvm::BasicBlock* missBB = llvm::BasicBlock::Create(context_, "find.miss", fn);

    fb.SetInsertPoint(entryBB);
    llvm::AllocaInst* iAlloca = fb.CreateAlloca(i32Ty, nullptr, "i");
    fb.CreateStore(fb.getInt32(0), iAlloca);
    fb.CreateBr(condBB);

    fb.SetInsertPoint(condBB);
    llvm::Value* iCur = fb.CreateLoad(i32Ty, iAlloca, "i.cur");
    fb.CreateCondBr(fb.CreateICmpSLT(iCur, nArg, "find.cmp"), bodyBB, missBB);

    fb.SetInsertPoint(bodyBB);
    llvm::Value* elemPtr = fb.CreateInBoundsGEP(i32Ty, dataArg, {iCur}, "elem.ptr");
    llvm::Value* elemVal = fb.CreateLoad(i32Ty, elemPtr, "elem.val");
    fb.CreateCondBr(fb.CreateICmpEQ(elemVal, xArg, "find.eq"), foundBB, stepBB);

    fb.SetInsertPoint(stepBB);
    fb.CreateStore(fb.CreateAdd(iCur, fb.getInt32(1)), iAlloca);
    fb.CreateBr(condBB);

    fb.SetInsertPoint(foundBB);
    fb.CreateRet(iCur);

    fb.SetInsertPoint(missBB);
    fb.CreateRet(fb.getInt32(-1));

    return fn;
}

llvm::Function* LLVMCodegen::getOrCreateSetAddHelper() {
    if (llvm::Function* existing = module_->getFunction("__uplus_set_add")) {
        return existing;
    }

    llvm::Function* findFn = getOrCreateSetFindHelper();
    llvm::FunctionCallee printfFn = getPrintfFunction();

    llvm::Type* ptrTy = llvm::PointerType::getUnqual(context_);
    llvm::Type* i32Ty = builder_.getInt32Ty();
    llvm::FunctionType* fnTy = llvm::FunctionType::get(
        llvm::Type::getVoidTy(context_), {ptrTy, ptrTy, i32Ty}, false);
    llvm::Function* fn = llvm::Function::Create(
        fnTy, llvm::Function::InternalLinkage, "__uplus_set_add", module_.get());

    auto argIt = fn->arg_begin();
    llvm::Argument* dataArg = &(*argIt++);
    llvm::Argument* countArg = &(*argIt++);
    llvm::Argument* xArg = &(*argIt);
    dataArg->setName("data");
    countArg->setName("count");
    xArg->setName("x");

    llvm::FunctionCallee exitFn = module_->getOrInsertFunction(
        "exit",
        llvm::FunctionType::get(llvm::Type::getVoidTy(context_), {i32Ty}, false));

    llvm::IRBuilder<> fb(context_);
    llvm::BasicBlock* entryBB = llvm::BasicBlock::Create(context_, "entry", fn);
    llvm::BasicBlock* checkBB = llvm::BasicBlock::Create(context_, "add.check", fn);
    llvm::BasicBlock* overflowBB = llvm::BasicBlock::Create(context_, "add.overflow", fn);
    llvm::BasicBlock* insertBB = llvm::BasicBlock::Create(context_, "add.insert", fn);
    llvm::BasicBlock* doneBB = llvm::BasicBlock::Create(context_, "add.done", fn);

    fb.SetInsertPoint(entryBB);
    llvm::Value* n = fb.CreateLoad(i32Ty, countArg, "n");
    llvm::Value* idx = fb.CreateCall(findFn, {dataArg, n, xArg}, "idx");
    fb.CreateCondBr(fb.CreateICmpSGE(idx, fb.getInt32(0), "exists"), doneBB, checkBB);

    fb.SetInsertPoint(checkBB);
    fb.CreateCondBr(
        fb.CreateICmpSGE(n, fb.getInt32(kSetCapacity), "full"), overflowBB, insertBB);

    fb.SetInsertPoint(overflowBB);
    llvm::Value* errFmt = fb.CreateGlobalString(
        "U+ runtime error: set capacity (%d) exceeded\n", "set.overflow");
    fb.CreateCall(printfFn, {errFmt, fb.getInt32(kSetCapacity)});
    fb.CreateCall(exitFn, {fb.getInt32(1)});
    fb.CreateUnreachable();

    fb.SetInsertPoint(insertBB);
    llvm::Value* slot = fb.CreateInBoundsGEP(i32Ty, dataArg, {n}, "slot");
    fb.CreateStore(xArg, slot);
    fb.CreateStore(fb.CreateAdd(n, fb.getInt32(1)), countArg);
    fb.CreateBr(doneBB);

    fb.SetInsertPoint(doneBB);
    fb.CreateRetVoid();

    return fn;
}

llvm::Function* LLVMCodegen::getOrCreateSetRemoveHelper() {
    if (llvm::Function* existing = module_->getFunction("__uplus_set_remove")) {
        return existing;
    }

    llvm::Function* findFn = getOrCreateSetFindHelper();

    llvm::Type* ptrTy = llvm::PointerType::getUnqual(context_);
    llvm::Type* i32Ty = builder_.getInt32Ty();
    llvm::FunctionType* fnTy = llvm::FunctionType::get(
        llvm::Type::getVoidTy(context_), {ptrTy, ptrTy, i32Ty}, false);
    llvm::Function* fn = llvm::Function::Create(
        fnTy, llvm::Function::InternalLinkage, "__uplus_set_remove", module_.get());

    auto argIt = fn->arg_begin();
    llvm::Argument* dataArg = &(*argIt++);
    llvm::Argument* countArg = &(*argIt++);
    llvm::Argument* xArg = &(*argIt);
    dataArg->setName("data");
    countArg->setName("count");
    xArg->setName("x");

    llvm::IRBuilder<> fb(context_);
    llvm::BasicBlock* entryBB = llvm::BasicBlock::Create(context_, "entry", fn);
    llvm::BasicBlock* shiftInitBB = llvm::BasicBlock::Create(context_, "rm.init", fn);
    llvm::BasicBlock* shiftCondBB = llvm::BasicBlock::Create(context_, "rm.cond", fn);
    llvm::BasicBlock* shiftBodyBB = llvm::BasicBlock::Create(context_, "rm.body", fn);
    llvm::BasicBlock* finishBB = llvm::BasicBlock::Create(context_, "rm.finish", fn);
    llvm::BasicBlock* doneBB = llvm::BasicBlock::Create(context_, "rm.done", fn);

    fb.SetInsertPoint(entryBB);
    llvm::AllocaInst* jAlloca = fb.CreateAlloca(i32Ty, nullptr, "j");
    llvm::Value* n = fb.CreateLoad(i32Ty, countArg, "n");
    llvm::Value* last = fb.CreateSub(n, fb.getInt32(1), "last");
    llvm::Value* idx = fb.CreateCall(findFn, {dataArg, n, xArg}, "idx");
    fb.CreateCondBr(fb.CreateICmpSGE(idx, fb.getInt32(0), "exists"), shiftInitBB, doneBB);

    fb.SetInsertPoint(shiftInitBB);
    fb.CreateStore(idx, jAlloca);
    fb.CreateBr(shiftCondBB);

    fb.SetInsertPoint(shiftCondBB);
    llvm::Value* jCur = fb.CreateLoad(i32Ty, jAlloca, "j.cur");
    fb.CreateCondBr(fb.CreateICmpSLT(jCur, last, "rm.cmp"), shiftBodyBB, finishBB);

    fb.SetInsertPoint(shiftBodyBB);
    llvm::Value* jNext = fb.CreateAdd(jCur, fb.getInt32(1), "j.next");
    llvm::Value* srcPtr = fb.CreateInBoundsGEP(i32Ty, dataArg, {jNext}, "src");
    llvm::Value* dstPtr = fb.CreateInBoundsGEP(i32Ty, dataArg, {jCur}, "dst");
    fb.CreateStore(fb.CreateLoad(i32Ty, srcPtr, "moved"), dstPtr);
    fb.CreateStore(jNext, jAlloca);
    fb.CreateBr(shiftCondBB);

    fb.SetInsertPoint(finishBB);
    fb.CreateStore(last, countArg);
    fb.CreateBr(doneBB);

    fb.SetInsertPoint(doneBB);
    fb.CreateRetVoid();

    return fn;
}

llvm::Function* LLVMCodegen::getOrCreateSetPrintHelper() {
    if (llvm::Function* existing = module_->getFunction("__uplus_set_print")) {
        return existing;
    }

    llvm::FunctionCallee printfFn = getPrintfFunction();

    llvm::Type* ptrTy = llvm::PointerType::getUnqual(context_);
    llvm::Type* i32Ty = builder_.getInt32Ty();
    llvm::FunctionType* fnTy = llvm::FunctionType::get(
        llvm::Type::getVoidTy(context_), {ptrTy, i32Ty}, false);
    llvm::Function* fn = llvm::Function::Create(
        fnTy, llvm::Function::InternalLinkage, "__uplus_set_print", module_.get());

    auto argIt = fn->arg_begin();
    llvm::Argument* dataArg = &(*argIt++);
    llvm::Argument* nArg = &(*argIt);
    dataArg->setName("data");
    nArg->setName("n");

    llvm::IRBuilder<> fb(context_);
    llvm::BasicBlock* entryBB = llvm::BasicBlock::Create(context_, "entry", fn);
    llvm::BasicBlock* condBB = llvm::BasicBlock::Create(context_, "sp.cond", fn);
    llvm::BasicBlock* bodyBB = llvm::BasicBlock::Create(context_, "sp.body", fn);
    llvm::BasicBlock* endBB = llvm::BasicBlock::Create(context_, "sp.end", fn);

    fb.SetInsertPoint(entryBB);
    llvm::AllocaInst* iAlloca = fb.CreateAlloca(i32Ty, nullptr, "i");
    llvm::Value* openFmt = fb.CreateGlobalString("{", "set.open");
    llvm::Value* closeFmt = fb.CreateGlobalString("}", "set.close");
    llvm::Value* firstFmt = fb.CreateGlobalString("%d", "set.first");
    llvm::Value* restFmt = fb.CreateGlobalString(", %d", "set.rest");
    fb.CreateCall(printfFn, {openFmt});
    fb.CreateStore(fb.getInt32(0), iAlloca);
    fb.CreateBr(condBB);

    fb.SetInsertPoint(condBB);
    llvm::Value* iCur = fb.CreateLoad(i32Ty, iAlloca, "i.cur");
    fb.CreateCondBr(fb.CreateICmpSLT(iCur, nArg, "sp.cmp"), bodyBB, endBB);

    fb.SetInsertPoint(bodyBB);
    llvm::Value* fmt = fb.CreateSelect(
        fb.CreateICmpEQ(iCur, fb.getInt32(0), "is.first"), firstFmt, restFmt, "sp.fmt");
    llvm::Value* elemPtr = fb.CreateInBoundsGEP(i32Ty, dataArg, {iCur}, "elem.ptr");
    llvm::Value* elemVal = fb.CreateLoad(i32Ty, elemPtr, "elem.val");
    fb.CreateCall(printfFn, {fmt, elemVal});
    fb.CreateStore(fb.CreateAdd(iCur, fb.getInt32(1)), iAlloca);
    fb.CreateBr(condBB);

    fb.SetInsertPoint(endBB);
    fb.CreateCall(printfFn, {closeFmt});
    fb.CreateRetVoid();

    return fn;
}

llvm::Function* LLVMCodegen::getOrCreateDictPutHelper() {
    if (llvm::Function* existing = module_->getFunction("__uplus_dict_put")) {
        return existing;
    }

    llvm::Function* findFn = getOrCreateSetFindHelper();
    llvm::Function* addFn = getOrCreateSetAddHelper();

    llvm::Type* ptrTy = llvm::PointerType::getUnqual(context_);
    llvm::Type* i32Ty = builder_.getInt32Ty();
    llvm::FunctionType* fnTy = llvm::FunctionType::get(
        llvm::Type::getVoidTy(context_), {ptrTy, ptrTy, ptrTy, i32Ty, i32Ty}, false);
    llvm::Function* fn = llvm::Function::Create(
        fnTy, llvm::Function::InternalLinkage, "__uplus_dict_put", module_.get());

    auto argIt = fn->arg_begin();
    llvm::Argument* keysArg = &(*argIt++);
    llvm::Argument* valsArg = &(*argIt++);
    llvm::Argument* countArg = &(*argIt++);
    llvm::Argument* kArg = &(*argIt++);
    llvm::Argument* vArg = &(*argIt);
    keysArg->setName("keys");
    valsArg->setName("vals");
    countArg->setName("count");
    kArg->setName("k");
    vArg->setName("v");

    llvm::IRBuilder<> fb(context_);
    llvm::BasicBlock* entryBB = llvm::BasicBlock::Create(context_, "entry", fn);
    llvm::BasicBlock* newBB = llvm::BasicBlock::Create(context_, "put.new", fn);
    llvm::BasicBlock* storeBB = llvm::BasicBlock::Create(context_, "put.store", fn);

    fb.SetInsertPoint(entryBB);
    llvm::Value* n = fb.CreateLoad(i32Ty, countArg, "n");
    llvm::Value* idx = fb.CreateCall(findFn, {keysArg, n, kArg}, "idx");
    fb.CreateCondBr(fb.CreateICmpSGE(idx, fb.getInt32(0), "exists"), storeBB, newBB);

    fb.SetInsertPoint(newBB);
    fb.CreateCall(addFn, {keysArg, countArg, kArg});
    fb.CreateBr(storeBB);

    fb.SetInsertPoint(storeBB);
    llvm::PHINode* slot = fb.CreatePHI(i32Ty, 2, "slot");
    slot->addIncoming(idx, entryBB);
    slot->addIncoming(n, newBB);
    llvm::Value* valPtr = fb.CreateInBoundsGEP(i32Ty, valsArg, {slot}, "val.ptr");
    fb.CreateStore(vArg, valPtr);
    fb.CreateRetVoid();

    return fn;
}

llvm::Function* LLVMCodegen::getOrCreateDictGetHelper() {
    if (llvm::Function* existing = module_->getFunction("__uplus_dict_get")) {
        return existing;
    }

    llvm::Function* findFn = getOrCreateSetFindHelper();
    llvm::FunctionCallee printfFn = getPrintfFunction();

    llvm::Type* ptrTy = llvm::PointerType::getUnqual(context_);
    llvm::Type* i32Ty = builder_.getInt32Ty();
    llvm::FunctionType* fnTy = llvm::FunctionType::get(i32Ty, {ptrTy, ptrTy, i32Ty, i32Ty}, false);
    llvm::Function* fn = llvm::Function::Create(
        fnTy, llvm::Function::InternalLinkage, "__uplus_dict_get", module_.get());

    auto argIt = fn->arg_begin();
    llvm::Argument* keysArg = &(*argIt++);
    llvm::Argument* valsArg = &(*argIt++);
    llvm::Argument* nArg = &(*argIt++);
    llvm::Argument* kArg = &(*argIt);
    keysArg->setName("keys");
    valsArg->setName("vals");
    nArg->setName("n");
    kArg->setName("k");

    llvm::FunctionCallee exitFn = module_->getOrInsertFunction(
        "exit",
        llvm::FunctionType::get(llvm::Type::getVoidTy(context_), {i32Ty}, false));

    llvm::IRBuilder<> fb(context_);
    llvm::BasicBlock* entryBB = llvm::BasicBlock::Create(context_, "entry", fn);
    llvm::BasicBlock* hitBB = llvm::BasicBlock::Create(context_, "get.hit", fn);
    llvm::BasicBlock* missBB = llvm::BasicBlock::Create(context_, "get.miss", fn);

    fb.SetInsertPoint(entryBB);
    llvm::Value* idx = fb.CreateCall(findFn, {keysArg, nArg, kArg}, "idx");
    fb.CreateCondBr(fb.CreateICmpSGE(idx, fb.getInt32(0), "exists"), hitBB, missBB);

    fb.SetInsertPoint(hitBB);
    llvm::Value* valPtr = fb.CreateInBoundsGEP(i32Ty, valsArg, {idx}, "val.ptr");
    fb.CreateRet(fb.CreateLoad(i32Ty, valPtr, "val"));

    fb.SetInsertPoint(missBB);
    llvm::Value* errFmt = fb.CreateGlobalString(
        "U+ runtime error: key %d not found in dictionary\n", "dict.missing");
    fb.CreateCall(printfFn, {errFmt, kArg});
    fb.CreateCall(exitFn, {fb.getInt32(1)});
    fb.CreateUnreachable();

    return fn;
}

llvm::Function* LLVMCodegen::getOrCreateDictPrintHelper() {
    if (llvm::Function* existing = module_->getFunction("__uplus_dict_print")) {
        return existing;
    }

    llvm::FunctionCallee printfFn = getPrintfFunction();

    llvm::Type* ptrTy = llvm::PointerType::getUnqual(context_);
    llvm::Type* i32Ty = builder_.getInt32Ty();
    llvm::FunctionType* fnTy = llvm::FunctionType::get(
        llvm::Type::getVoidTy(context_), {ptrTy, ptrTy, i32Ty}, false);
    llvm::Function* fn = llvm::Function::Create(
        fnTy, llvm::Function::InternalLinkage, "__uplus_dict_print", module_.get());

    auto argIt = fn->arg_begin();
    llvm::Argument* keysArg = &(*argIt++);
    llvm::Argument* valsArg = &(*argIt++);
    llvm::Argument* nArg = &(*argIt);
    keysArg->setName("keys");
    valsArg->setName("vals");
    nArg->setName("n");

    llvm::IRBuilder<> fb(context_);
    llvm::BasicBlock* entryBB = llvm::BasicBlock::Create(context_, "entry", fn);
    llvm::BasicBlock* condBB = llvm::BasicBlock::Create(context_, "dp.cond", fn);
    llvm::BasicBlock* bodyBB = llvm::BasicBlock::Create(context_, "dp.body", fn);
    llvm::BasicBlock* endBB = llvm::BasicBlock::Create(context_, "dp.end", fn);

    fb.SetInsertPoint(entryBB);
    llvm::AllocaInst* iAlloca = fb.CreateAlloca(i32Ty, nullptr, "i");
    llvm::Value* openFmt = fb.CreateGlobalString("{", "dict.open");
    llvm::Value* closeFmt = fb.CreateGlobalString("}", "dict.close");
    llvm::Value* firstFmt = fb.CreateGlobalString("%d: %d", "dict.first");
    llvm::Value* restFmt = fb.CreateGlobalString(", %d: %d", "dict.rest");
    fb.CreateCall(printfFn, {openFmt});
    fb.CreateStore(fb.getInt32(0), iAlloca);
    fb.CreateBr(condBB);

    fb.SetInsertPoint(condBB);
    llvm::Value* iCur = fb.CreateLoad(i32Ty, iAlloca, "i.cur");
    fb.CreateCondBr(fb.CreateICmpSLT(iCur, nArg, "dp.cmp"), bodyBB, endBB);

    fb.SetInsertPoint(bodyBB);
    llvm::Value* fmt = fb.CreateSelect(
        fb.CreateICmpEQ(iCur, fb.getInt32(0), "is.first"), firstFmt, restFmt, "dp.fmt");
    llvm::Value* kPtr = fb.CreateInBoundsGEP(i32Ty, keysArg, {iCur}, "k.ptr");
    llvm::Value* vPtr = fb.CreateInBoundsGEP(i32Ty, valsArg, {iCur}, "v.ptr");
    fb.CreateCall(printfFn, {fmt, fb.CreateLoad(i32Ty, kPtr, "k"), fb.CreateLoad(i32Ty, vPtr, "v")});
    fb.CreateStore(fb.CreateAdd(iCur, fb.getInt32(1)), iAlloca);
    fb.CreateBr(condBB);

    fb.SetInsertPoint(endBB);
    fb.CreateCall(printfFn, {closeFmt});
    fb.CreateRetVoid();

    return fn;
}

llvm::Function* LLVMCodegen::getOrCreateSumHelper() {
    if (llvm::Function* existing = module_->getFunction("__uplus_sum")) {
        return existing;
    }

    llvm::Type* ptrTy = llvm::PointerType::getUnqual(context_);
    llvm::Type* i32Ty = builder_.getInt32Ty();
    llvm::FunctionType* fnTy = llvm::FunctionType::get(i32Ty, {ptrTy, i32Ty}, false);
    llvm::Function* fn = llvm::Function::Create(
        fnTy, llvm::Function::InternalLinkage, "__uplus_sum", module_.get());

    auto argIt = fn->arg_begin();
    llvm::Argument* dataArg = &(*argIt++);
    llvm::Argument* nArg = &(*argIt);
    dataArg->setName("data");
    nArg->setName("n");

    llvm::IRBuilder<> fb(context_);
    llvm::BasicBlock* entryBB = llvm::BasicBlock::Create(context_, "entry", fn);
    llvm::BasicBlock* condBB = llvm::BasicBlock::Create(context_, "sum.cond", fn);
    llvm::BasicBlock* bodyBB = llvm::BasicBlock::Create(context_, "sum.body", fn);
    llvm::BasicBlock* endBB = llvm::BasicBlock::Create(context_, "sum.end", fn);

    fb.SetInsertPoint(entryBB);
    llvm::AllocaInst* iAlloca = fb.CreateAlloca(i32Ty, nullptr, "i");
    llvm::AllocaInst* accAlloca = fb.CreateAlloca(i32Ty, nullptr, "acc");
    fb.CreateStore(fb.getInt32(0), iAlloca);
    fb.CreateStore(fb.getInt32(0), accAlloca);
    fb.CreateBr(condBB);

    fb.SetInsertPoint(condBB);
    llvm::Value* iCur = fb.CreateLoad(i32Ty, iAlloca, "i.cur");
    fb.CreateCondBr(fb.CreateICmpSLT(iCur, nArg, "sum.cmp"), bodyBB, endBB);

    fb.SetInsertPoint(bodyBB);
    llvm::Value* elemPtr = fb.CreateInBoundsGEP(i32Ty, dataArg, {iCur}, "elem.ptr");
    llvm::Value* elemVal = fb.CreateLoad(i32Ty, elemPtr, "elem");
    llvm::Value* accCur = fb.CreateLoad(i32Ty, accAlloca, "acc.cur");
    fb.CreateStore(fb.CreateAdd(accCur, elemVal, "acc.next"), accAlloca);
    fb.CreateStore(fb.CreateAdd(iCur, fb.getInt32(1), "i.next"), iAlloca);
    fb.CreateBr(condBB);

    fb.SetInsertPoint(endBB);
    fb.CreateRet(fb.CreateLoad(i32Ty, accAlloca, "sum.res"));

    return fn;
}

llvm::Function* LLVMCodegen::getOrCreateAvgHelper() {
    if (llvm::Function* existing = module_->getFunction("__uplus_avg")) {
        return existing;
    }

    llvm::Function* sumFn = getOrCreateSumHelper();
    llvm::FunctionCallee printfFn = getPrintfFunction();

    llvm::Type* ptrTy = llvm::PointerType::getUnqual(context_);
    llvm::Type* i32Ty = builder_.getInt32Ty();
    llvm::FunctionType* fnTy = llvm::FunctionType::get(i32Ty, {ptrTy, i32Ty}, false);
    llvm::Function* fn = llvm::Function::Create(
        fnTy, llvm::Function::InternalLinkage, "__uplus_avg", module_.get());

    auto argIt = fn->arg_begin();
    llvm::Argument* dataArg = &(*argIt++);
    llvm::Argument* nArg = &(*argIt);
    dataArg->setName("data");
    nArg->setName("n");

    llvm::FunctionCallee exitFn = module_->getOrInsertFunction(
        "exit",
        llvm::FunctionType::get(llvm::Type::getVoidTy(context_), {i32Ty}, false));

    llvm::IRBuilder<> fb(context_);
    llvm::BasicBlock* entryBB = llvm::BasicBlock::Create(context_, "entry", fn);
    llvm::BasicBlock* emptyBB = llvm::BasicBlock::Create(context_, "avg.empty", fn);
    llvm::BasicBlock* okBB = llvm::BasicBlock::Create(context_, "avg.ok", fn);

    fb.SetInsertPoint(entryBB);
    fb.CreateCondBr(fb.CreateICmpSLE(nArg, fb.getInt32(0), "is.empty"), emptyBB, okBB);

    fb.SetInsertPoint(emptyBB);
    llvm::Value* errFmt = fb.CreateGlobalString(
        "U+ runtime error: avg() called on empty collection\n", "avg.empty.msg");
    fb.CreateCall(printfFn, {errFmt});
    fb.CreateCall(exitFn, {fb.getInt32(1)});
    fb.CreateUnreachable();

    fb.SetInsertPoint(okBB);
    llvm::Value* total = fb.CreateCall(sumFn, {dataArg, nArg}, "avg.sum");
    fb.CreateRet(fb.CreateSDiv(total, nArg, "avg.res"));

    return fn;
}

llvm::Function* LLVMCodegen::getOrCreateBoundsCheckHelper() {
    if (llvm::Function* existing = module_->getFunction("__uplus_bounds_check")) {
        return existing;
    }

    llvm::FunctionCallee printfFn = getPrintfFunction();
    llvm::Type* i32Ty = builder_.getInt32Ty();
    llvm::FunctionType* fnTy = llvm::FunctionType::get(
        llvm::Type::getVoidTy(context_), {i32Ty, i32Ty}, false);
    llvm::Function* fn = llvm::Function::Create(
        fnTy, llvm::Function::InternalLinkage, "__uplus_bounds_check", module_.get());

    auto argIt = fn->arg_begin();
    llvm::Argument* idxArg = &(*argIt++);
    llvm::Argument* sizeArg = &(*argIt);
    idxArg->setName("idx");
    sizeArg->setName("size");

    llvm::FunctionCallee exitFn = module_->getOrInsertFunction(
        "exit",
        llvm::FunctionType::get(llvm::Type::getVoidTy(context_), {i32Ty}, false));

    llvm::IRBuilder<> fb(context_);
    llvm::BasicBlock* entryBB = llvm::BasicBlock::Create(context_, "entry", fn);
    llvm::BasicBlock* failBB = llvm::BasicBlock::Create(context_, "bounds.fail", fn);
    llvm::BasicBlock* okBB = llvm::BasicBlock::Create(context_, "bounds.ok", fn);

    fb.SetInsertPoint(entryBB);
  
    llvm::Value* oob = fb.CreateICmpUGE(idxArg, sizeArg, "is.oob");
    fb.CreateCondBr(oob, failBB, okBB);

    fb.SetInsertPoint(failBB);
    llvm::Value* errFmt = fb.CreateGlobalString(
        "U+ runtime error: array index %d out of bounds (size %d)\n", "arr.oob.msg");
    fb.CreateCall(printfFn, {errFmt, idxArg, sizeArg});
    fb.CreateCall(exitFn, {fb.getInt32(1)});
    fb.CreateUnreachable();

    fb.SetInsertPoint(okBB);
    fb.CreateRetVoid();

    return fn;
}

llvm::Function* LLVMCodegen::getOrCreateDivCheckHelper() {
    if (llvm::Function* existing = module_->getFunction("__uplus_div_check")) {
        return existing;
    }

    llvm::FunctionCallee printfFn = getPrintfFunction();
    llvm::Type* i32Ty = builder_.getInt32Ty();
    llvm::FunctionType* fnTy = llvm::FunctionType::get(
        llvm::Type::getVoidTy(context_), {i32Ty}, false);
    llvm::Function* fn = llvm::Function::Create(
        fnTy, llvm::Function::InternalLinkage, "__uplus_div_check", module_.get());

    llvm::Argument* divArg = &(*fn->arg_begin());
    divArg->setName("divisor");

    llvm::FunctionCallee exitFn = module_->getOrInsertFunction(
        "exit",
        llvm::FunctionType::get(llvm::Type::getVoidTy(context_), {i32Ty}, false));

    llvm::IRBuilder<> fb(context_);
    llvm::BasicBlock* entryBB = llvm::BasicBlock::Create(context_, "entry", fn);
    llvm::BasicBlock* failBB = llvm::BasicBlock::Create(context_, "div.fail", fn);
    llvm::BasicBlock* okBB = llvm::BasicBlock::Create(context_, "div.ok", fn);

    fb.SetInsertPoint(entryBB);
    llvm::Value* isZero = fb.CreateICmpEQ(divArg, fb.getInt32(0), "is.divzero");
    fb.CreateCondBr(isZero, failBB, okBB);

    fb.SetInsertPoint(failBB);
    llvm::Value* errFmt = fb.CreateGlobalString(
        "U+ runtime error: division by zero\n", "div.zero.msg");
    fb.CreateCall(printfFn, {errFmt});
    fb.CreateCall(exitFn, {fb.getInt32(1)});
    fb.CreateUnreachable();

    fb.SetInsertPoint(okBB);
    fb.CreateRetVoid();

    return fn;
}

bool LLVMCodegen::codegenDictDecl(const DictDeclStmt* stmt) {
    llvm::Function* curFunc = builder_.GetInsertBlock()->getParent();
    llvm::ArrayType* bufTy = llvm::ArrayType::get(builder_.getInt32Ty(), kSetCapacity);
    llvm::AllocaInst* keysAlloca = createEntryBlockAlloca(curFunc, stmt->name(), bufTy);
    llvm::AllocaInst* valsAlloca = createEntryBlockAlloca(curFunc, stmt->name() + ".vals", bufTy);
    llvm::AllocaInst* countAlloca = createEntryBlockAlloca(curFunc, stmt->name() + ".count", builder_.getInt32Ty());
    builder_.CreateStore(builder_.getInt32(0), countAlloca);

    llvm::Function* putFn = getOrCreateDictPutHelper();
    for (size_t i = 0; i < stmt->keys().size(); ++i) {
        llvm::Value* k = codegenExpr(stmt->keys()[i].get());
        llvm::Value* v = codegenExpr(stmt->values()[i].get());
        if (!k || !v) return false;
        builder_.CreateCall(putFn, {keysAlloca, valsAlloca, countAlloca, k, v});
    }

    LocalVarInfo info{keysAlloca, nullptr, 0, countAlloca};
    info.dictVals = valsAlloca;
    scopeStack_.back()[stmt->name()] = info;
    return true;
}

bool LLVMCodegen::generate(const Program& program) {
    boolFuncs_.clear();
    for (const auto& func : program.functions()) {
        if (func->returnType() == "Bool") {
            boolFuncs_.insert(func->name());
        }
        std::vector<llvm::Type*> paramTypes(func->params().size(), llvm::Type::getInt32Ty(context_));
        llvm::FunctionType* fnType = llvm::FunctionType::get(
            llvm::Type::getInt32Ty(context_),
            paramTypes,
            /*isVarArg=*/false
        );

        std::string llvmFnName = mangleFunctionName(func->name());
        llvm::Function::LinkageTypes linkage = (llvmFnName == "main")
            ? llvm::Function::ExternalLinkage
            : llvm::Function::InternalLinkage;
        llvm::Function* llvmFunc = llvm::Function::Create(
            fnType,
            linkage,
            llvmFnName,
            module_.get()
        );

        unsigned idx = 0;
        for (auto& arg : llvmFunc->args()) {
            arg.setName(sanitizeLLVMName(func->params()[idx++].name));
        }
    }

    for (const auto& func : program.functions()) {
        if (!codegenFunction(func.get())) {
            return false;
        }
    }

    return verify();
}

llvm::Function* LLVMCodegen::codegenFunction(const FunctionDecl* func) {
    llvm::Function* llvmFunc = module_->getFunction(mangleFunctionName(func->name()));
    if (!llvmFunc) {
        diag_.error(func->location(), "Internal error: Function '" + func->name() + "' was not declared in module");
        return nullptr;
    }

    llvm::BasicBlock* entryBB = llvm::BasicBlock::Create(context_, "entry", llvmFunc);
    builder_.SetInsertPoint(entryBB);

    scopeStack_.clear();
    loopStack_.clear();
    pushScope();

    size_t paramIdx = 0;
    for (auto& arg : llvmFunc->args()) {
        const std::string& origName = func->params()[paramIdx].name;
        llvm::AllocaInst* alloca = createEntryBlockAlloca(llvmFunc, origName, builder_.getInt32Ty());
        builder_.CreateStore(&arg, alloca);
        bool paramIsBool = (paramIdx < func->params().size() && func->params()[paramIdx].typeName == "Bool");
        ++paramIdx;
        scopeStack_.back()[origName] = LocalVarInfo{alloca, nullptr, 0, nullptr, nullptr, paramIsBool};
    }

    bool ok = true;
    if (func->body()) {
        llvm::Value* retVal = codegenExpr(func->body());
        if (!retVal) {
            ok = false;
        } else {
            builder_.CreateRet(retVal);
        }
    } else if (func->bodyBlock()) {
        ok = codegenBlock(func->bodyBlock(), /*createScope=*/false);
        if (ok && !builder_.GetInsertBlock()->getTerminator()) {
            builder_.CreateRet(builder_.getInt32(0));
        }
    } else {
        diag_.error(func->location(), "Function '" + func->name() + "' has no body");
        ok = false;
    }

    popScope();
    if (!ok) {
        return nullptr;
    }

    std::string errStr;
    llvm::raw_string_ostream errStream(errStr);
    if (llvm::verifyFunction(*llvmFunc, &errStream)) {
        diag_.error(func->location(), "LLVM function verification failed: " + errStr);
        return nullptr;
    }

    return llvmFunc;
}

bool LLVMCodegen::codegenBlock(const BlockStmt* block, bool createScope) {
    if (!block) return true;
    if (createScope) {
        pushScope();
    }
    bool ok = true;
    for (const auto& stmt : block->statements()) {
        if (builder_.GetInsertBlock()->getTerminator()) {
            break;
        }
        if (!codegenStmt(stmt.get())) {
            ok = false;
            break;
        }
    }
    if (createScope) {
        popScope();
    }
    return ok;
}

bool LLVMCodegen::isBoolExpr(const Expr* expr) const {
    if (!expr) return false;
    if (dynamic_cast<const BoolLiteral*>(expr) || dynamic_cast<const InExpr*>(expr)) {
        return true;
    }
    if (auto unary = dynamic_cast<const UnaryExpr*>(expr)) {
        if (unary->op() == UnaryOp::Not) {
            return true;
        }
    }
    if (auto bin = dynamic_cast<const BinaryExpr*>(expr)) {
        switch (bin->op()) {
            case BinaryOp::Eq:
            case BinaryOp::Neq:
            case BinaryOp::Lt:
            case BinaryOp::Le:
            case BinaryOp::Gt:
            case BinaryOp::Ge:
            case BinaryOp::And:
            case BinaryOp::Or:
                return true;
            default:
                break;
        }
    }
    if (auto call = dynamic_cast<const CallExpr*>(expr)) {
        if (boolFuncs_.count(call->callee()) > 0) {
            return true;
        }
    }
    if (auto var = dynamic_cast<const VariableRef*>(expr)) {
        const LocalVarInfo* info = lookupVar(var->name());
        if (info && info->isBool) {
            return true;
        }
    }
    return false;
}

bool LLVMCodegen::codegenPrintStmt(const PrintStmt* stmt) {
    llvm::FunctionCallee printfFn = getPrintfFunction();
    std::string fmt;
    std::vector<llvm::Value*> callArgs;
    callArgs.push_back(nullptr);

    auto flush = [&]() {
        if (fmt.empty()) return;
        callArgs[0] = builder_.CreateGlobalString(fmt, "printfmt");
        builder_.CreateCall(printfFn, callArgs, "printcall");
        fmt.clear();
        callArgs.assign(1, static_cast<llvm::Value*>(nullptr));
    };

    for (size_t i = 0; i < stmt->args().size(); ++i) {
        if (i > 0) {
            fmt += " ";
        }
        const Expr* arg = stmt->args()[i].get();
        if (auto strLit = dynamic_cast<const StringLiteral*>(arg)) {
            fmt += "%s";
            callArgs.push_back(builder_.CreateGlobalString(strLit->value(), "strlit"));
            continue;
        }
        if (auto var = dynamic_cast<const VariableRef*>(arg)) {
            const LocalVarInfo* info = lookupVar(var->name());
            if (info && info->setCount) {
                flush();
                llvm::Value* n = builder_.CreateLoad(builder_.getInt32Ty(), info->setCount, "set.n");
                if (info->dictVals) {
                    builder_.CreateCall(getOrCreateDictPrintHelper(), {info->alloca, info->dictVals, n});
                } else {
                    builder_.CreateCall(getOrCreateSetPrintHelper(), {info->alloca, n});
                }
                continue;
            }
        }
        llvm::Value* val = codegenExpr(arg);
        if (!val) return false;
        if (isBoolExpr(arg)) {
            llvm::Value* isNonZero = builder_.CreateICmpNE(val, builder_.getInt32(0), "bool.nz");
            llvm::Value* trueStr = builder_.CreateGlobalString("TRUE", "bool.true");
            llvm::Value* falseStr = builder_.CreateGlobalString("FALSE", "bool.false");
            llvm::Value* boolStr = builder_.CreateSelect(isNonZero, trueStr, falseStr, "bool.str");
            fmt += "%s";
            callArgs.push_back(boolStr);
        } else {
            fmt += "%d";
            callArgs.push_back(val);
        }
    }
    fmt += "\n";
    flush();
    return true;
}

bool LLVMCodegen::codegenSetDecl(const SetDeclStmt* stmt) {
    llvm::Function* curFunc = builder_.GetInsertBlock()->getParent();
    llvm::ArrayType* bufTy = llvm::ArrayType::get(builder_.getInt32Ty(), kSetCapacity);
    llvm::AllocaInst* dataAlloca = createEntryBlockAlloca(curFunc, stmt->name(), bufTy);
    llvm::AllocaInst* countAlloca = createEntryBlockAlloca(curFunc, stmt->name() + ".count", builder_.getInt32Ty());
    builder_.CreateStore(builder_.getInt32(0), countAlloca);

    llvm::Function* addFn = getOrCreateSetAddHelper();
    for (const auto& elem : stmt->elements()) {
        llvm::Value* v = codegenExpr(elem.get());
        if (!v) return false;
        builder_.CreateCall(addFn, {dataAlloca, countAlloca, v});
    }

    scopeStack_.back()[stmt->name()] = LocalVarInfo{dataAlloca, nullptr, 0, countAlloca};
    return true;
}

bool LLVMCodegen::codegenSetUpdate(const AssignStmt* stmt, const LocalVarInfo* info) {
    const auto* bin = dynamic_cast<const BinaryExpr*>(stmt->valueExpr());
    if (!bin) {
        diag_.error(stmt->location(), "Internal error: malformed set update in codegen");
        return false;
    }
    llvm::Value* v = codegenExpr(bin->rhs());
    if (!v) return false;
    llvm::Function* fn = bin->op() == BinaryOp::Add
        ? getOrCreateSetAddHelper()
        : getOrCreateSetRemoveHelper();
    builder_.CreateCall(fn, {info->alloca, info->setCount, v});
    return true;
}

bool LLVMCodegen::codegenForEachStmt(const ForEachStmt* stmt) {
    const LocalVarInfo* setInfo = lookupVar(stmt->setName());
    if (!setInfo || !setInfo->setCount) {
        diag_.error(stmt->location(), "Unknown set in codegen for-each: " + stmt->setName());
        return false;
    }
    llvm::AllocaInst* dataAlloca = setInfo->alloca;
    llvm::AllocaInst* countAlloca = setInfo->setCount;

    llvm::Type* i32Ty = builder_.getInt32Ty();
    llvm::Function* curFunc = builder_.GetInsertBlock()->getParent();
    pushScope();
    llvm::AllocaInst* varAlloca = createEntryBlockAlloca(curFunc, stmt->varName(), i32Ty);
    llvm::AllocaInst* idxAlloca = createEntryBlockAlloca(curFunc, "__fe_idx", i32Ty);
    builder_.CreateStore(builder_.getInt32(0), idxAlloca);
    scopeStack_.back()[stmt->varName()] = LocalVarInfo{varAlloca, nullptr, 0};

    llvm::BasicBlock* condBB = llvm::BasicBlock::Create(context_, "each.cond", curFunc);
    llvm::BasicBlock* bodyBB = llvm::BasicBlock::Create(context_, "each.body", curFunc);
    llvm::BasicBlock* stepBB = llvm::BasicBlock::Create(context_, "each.step", curFunc);
    llvm::BasicBlock* afterBB = llvm::BasicBlock::Create(context_, "each.end");

    builder_.CreateBr(condBB);

    builder_.SetInsertPoint(condBB);
    llvm::Value* curIdx = builder_.CreateLoad(i32Ty, idxAlloca, "each.idx");
    llvm::Value* n = builder_.CreateLoad(i32Ty, countAlloca, "each.n");
    builder_.CreateCondBr(builder_.CreateICmpSLT(curIdx, n, "eachcond"), bodyBB, afterBB);

    builder_.SetInsertPoint(bodyBB);
    llvm::Value* elemPtr = builder_.CreateInBoundsGEP(i32Ty, dataAlloca, {curIdx}, "each.ptr");
    builder_.CreateStore(builder_.CreateLoad(i32Ty, elemPtr, "each.elem"), varAlloca);
    loopStack_.push_back({stepBB, afterBB});
    bool ok = codegenBlock(stmt->body(), /*createScope=*/false);
    loopStack_.pop_back();
    if (!ok) {
        popScope();
        delete afterBB;
        return false;
    }
    if (!builder_.GetInsertBlock()->getTerminator()) {
        builder_.CreateBr(stepBB);
    }

    builder_.SetInsertPoint(stepBB);
    llvm::Value* idxVal = builder_.CreateLoad(i32Ty, idxAlloca, "each.cur");
    builder_.CreateStore(builder_.CreateAdd(idxVal, builder_.getInt32(1), "each.next"), idxAlloca);
    builder_.CreateBr(condBB);

    popScope();
    curFunc->insert(curFunc->end(), afterBB);
    builder_.SetInsertPoint(afterBB);
    return true;
}

llvm::Value* LLVMCodegen::codegenSwapTargetPtr(const SwapTarget& target) {
    const LocalVarInfo* info = lookupVar(target.name);
    if (!info) {
        diag_.error(target.loc, "Unknown swap target in codegen: " + target.name);
        return nullptr;
    }
    if (target.indexExpr) {
        if (!info->arrayType) {
            diag_.error(target.loc, "Swap target is not an array: " + target.name);
            return nullptr;
        }
        llvm::Value* idxVal = codegenExpr(target.indexExpr.get());
        if (!idxVal) return nullptr;
        builder_.CreateCall(
            getOrCreateBoundsCheckHelper(),
            {idxVal, builder_.getInt32(static_cast<uint32_t>(info->arraySize))});
        return builder_.CreateInBoundsGEP(
            info->arrayType,
            info->alloca,
            {builder_.getInt32(0), idxVal},
            "swap.elemptr"
        );
    }
    return info->alloca;
}

bool LLVMCodegen::codegenIfStmt(const IfStmt* stmt) {
    llvm::Value* condVal = codegenExpr(stmt->cond());
    if (!condVal) return false;

    llvm::Value* condBool = builder_.CreateICmpNE(condVal, builder_.getInt32(0), "ifcond");
    llvm::Function* curFunc = builder_.GetInsertBlock()->getParent();

    llvm::BasicBlock* thenBB = llvm::BasicBlock::Create(context_, "if.then", curFunc);
    llvm::BasicBlock* mergeBB = llvm::BasicBlock::Create(context_, "if.end");
    llvm::BasicBlock* elseBB = stmt->elseBranch()
        ? llvm::BasicBlock::Create(context_, "if.else")
        : mergeBB;

    builder_.CreateCondBr(condBool, thenBB, elseBB);

    bool needMerge = false;

    // Emit then branch
    builder_.SetInsertPoint(thenBB);
    if (!codegenBlock(stmt->thenBlock(), /*createScope=*/true)) {
        delete mergeBB;
        if (elseBB != mergeBB) delete elseBB;
        return false;
    }
    if (!builder_.GetInsertBlock()->getTerminator()) {
        builder_.CreateBr(mergeBB);
        needMerge = true;
    }

    // Emit else branch (if present)
    if (stmt->elseBranch()) {
        curFunc->insert(curFunc->end(), elseBB);
        builder_.SetInsertPoint(elseBB);
        if (!codegenStmt(stmt->elseBranch())) {
            delete mergeBB;
            return false;
        }
        if (!builder_.GetInsertBlock()->getTerminator()) {
            builder_.CreateBr(mergeBB);
            needMerge = true;
        }
    } else {
        needMerge = true;
    }

    if (needMerge) {
        curFunc->insert(curFunc->end(), mergeBB);
        builder_.SetInsertPoint(mergeBB);
    } else {
        delete mergeBB;
    }

    return true;
}

bool LLVMCodegen::codegenWhileStmt(const WhileStmt* stmt) {
    llvm::Function* curFunc = builder_.GetInsertBlock()->getParent();
    llvm::BasicBlock* condBB = llvm::BasicBlock::Create(context_, "while.cond", curFunc);
    llvm::BasicBlock* bodyBB = llvm::BasicBlock::Create(context_, "while.body", curFunc);
    llvm::BasicBlock* afterBB = llvm::BasicBlock::Create(context_, "while.end");

    builder_.CreateBr(condBB);

    builder_.SetInsertPoint(condBB);
    llvm::Value* condVal = codegenExpr(stmt->cond());
    if (!condVal) {
        delete afterBB;
        return false;
    }
    llvm::Value* condBool = builder_.CreateICmpNE(condVal, builder_.getInt32(0), "whilecond");
    builder_.CreateCondBr(condBool, bodyBB, afterBB);

    builder_.SetInsertPoint(bodyBB);
    loopStack_.push_back({condBB, afterBB});
    bool ok = codegenBlock(stmt->body(), /*createScope=*/true);
    loopStack_.pop_back();
    if (!ok) {
        delete afterBB;
        return false;
    }
    if (!builder_.GetInsertBlock()->getTerminator()) {
        builder_.CreateBr(condBB);
    }

    curFunc->insert(curFunc->end(), afterBB);
    builder_.SetInsertPoint(afterBB);
    return true;
}

bool LLVMCodegen::codegenForRangeStmt(const ForRangeStmt* stmt) {
    llvm::Value* startVal = codegenExpr(stmt->startExpr());
    llvm::Value* endVal = codegenExpr(stmt->endExpr());
    if (!startVal || !endVal) return false;

    llvm::Function* curFunc = builder_.GetInsertBlock()->getParent();
    pushScope();
    llvm::AllocaInst* iterAlloca = createEntryBlockAlloca(curFunc, stmt->varName(), builder_.getInt32Ty());
    builder_.CreateStore(startVal, iterAlloca);
    scopeStack_.back()[stmt->varName()] = LocalVarInfo{iterAlloca, nullptr, 0};

    llvm::BasicBlock* condBB = llvm::BasicBlock::Create(context_, "for.cond", curFunc);
    llvm::BasicBlock* bodyBB = llvm::BasicBlock::Create(context_, "for.body", curFunc);
    llvm::BasicBlock* stepBB = llvm::BasicBlock::Create(context_, "for.step", curFunc);
    llvm::BasicBlock* afterBB = llvm::BasicBlock::Create(context_, "for.end");

    builder_.CreateBr(condBB);

    builder_.SetInsertPoint(condBB);
    llvm::Value* curIter = builder_.CreateLoad(builder_.getInt32Ty(), iterAlloca, sanitizeLLVMName(stmt->varName()));
    llvm::Value* condBool = stmt->inclusive()
        ? builder_.CreateICmpSLE(curIter, endVal, "forcond")
        : builder_.CreateICmpSLT(curIter, endVal, "forcond");
    builder_.CreateCondBr(condBool, bodyBB, afterBB);

    builder_.SetInsertPoint(bodyBB);
    loopStack_.push_back({stepBB, afterBB});
    bool ok = codegenBlock(stmt->body(), /*createScope=*/false);
    loopStack_.pop_back();
    if (!ok) {
        popScope();
        delete afterBB;
        return false;
    }
    if (!builder_.GetInsertBlock()->getTerminator()) {
        builder_.CreateBr(stepBB);
    }

    builder_.SetInsertPoint(stepBB);
    llvm::Value* iterVal = builder_.CreateLoad(builder_.getInt32Ty(), iterAlloca, "iterval");
    llvm::Value* nextVal = builder_.CreateAdd(iterVal, builder_.getInt32(1), "nextiter");
    builder_.CreateStore(nextVal, iterAlloca);
    builder_.CreateBr(condBB);

    popScope();
    curFunc->insert(curFunc->end(), afterBB);
    builder_.SetInsertPoint(afterBB);
    return true;
}

bool LLVMCodegen::codegenStmt(const Stmt* stmt) {
    if (!stmt) return true;

    if (auto block = dynamic_cast<const BlockStmt*>(stmt)) {
        return codegenBlock(block, /*createScope=*/true);
    }

    if (auto exprStmt = dynamic_cast<const ExprStmt*>(stmt)) {
        return codegenExpr(exprStmt->expr()) != nullptr;
    }

    if (auto retStmt = dynamic_cast<const ReturnStmt*>(stmt)) {
        llvm::Value* val = codegenExpr(retStmt->value());
        if (!val) return false;
        builder_.CreateRet(val);
        return true;
    }

    if (auto printStmt = dynamic_cast<const PrintStmt*>(stmt)) {
        return codegenPrintStmt(printStmt);
    }

    if (auto varDecl = dynamic_cast<const VarDeclStmt*>(stmt)) {
        llvm::Value* initVal = codegenExpr(varDecl->initExpr());
        if (!initVal) return false;

        bool isBoolVar = (varDecl->typeName() == "Bool") || isBoolExpr(varDecl->initExpr());
        if (isBoolVar) {
            llvm::Value* nz = builder_.CreateICmpNE(initVal, builder_.getInt32(0), "bool.init");
            initVal = builder_.CreateZExt(nz, builder_.getInt32Ty(), "bool.i32");
        }

        llvm::Function* curFunc = builder_.GetInsertBlock()->getParent();
        llvm::AllocaInst* alloca = createEntryBlockAlloca(curFunc, varDecl->name(), builder_.getInt32Ty());
        builder_.CreateStore(initVal, alloca);
        scopeStack_.back()[varDecl->name()] = LocalVarInfo{alloca, nullptr, 0, nullptr, nullptr, isBoolVar};
        return true;
    }

    if (auto arrDecl = dynamic_cast<const ArrayDeclStmt*>(stmt)) {
        size_t sz = arrDecl->elements().size();
        llvm::Function* curFunc = builder_.GetInsertBlock()->getParent();
        llvm::ArrayType* arrTy = llvm::ArrayType::get(builder_.getInt32Ty(), sz);
        llvm::AllocaInst* arrAlloca = createEntryBlockAlloca(curFunc, arrDecl->name(), arrTy);

        for (size_t i = 0; i < sz; ++i) {
            llvm::Value* elemVal = codegenExpr(arrDecl->elements()[i].get());
            if (!elemVal) return false;
            llvm::Value* gep = builder_.CreateInBoundsGEP(
                arrTy,
                arrAlloca,
                {builder_.getInt32(0), builder_.getInt32(static_cast<uint32_t>(i))},
                "arr.init"
            );
            builder_.CreateStore(elemVal, gep);
        }

        scopeStack_.back()[arrDecl->name()] = LocalVarInfo{arrAlloca, arrTy, sz};
        return true;
    }

    if (auto setDecl = dynamic_cast<const SetDeclStmt*>(stmt)) {
        return codegenSetDecl(setDecl);
    }

    if (auto dictDecl = dynamic_cast<const DictDeclStmt*>(stmt)) {
        return codegenDictDecl(dictDecl);
    }

    if (auto forEach = dynamic_cast<const ForEachStmt*>(stmt)) {
        return codegenForEachStmt(forEach);
    }

    if (auto assignStmt = dynamic_cast<const AssignStmt*>(stmt)) {
        const LocalVarInfo* info = lookupVar(assignStmt->targetName());
        if (!info || !info->alloca) {
            diag_.error(assignStmt->location(), "Unknown variable in codegen assignment: " + assignStmt->targetName());
            return false;
        }
        if (info->setCount) {
            return codegenSetUpdate(assignStmt, info);
        }
        llvm::Value* val = codegenExpr(assignStmt->valueExpr());
        if (!val) return false;
        if (info->isBool) {
            llvm::Value* nz = builder_.CreateICmpNE(val, builder_.getInt32(0), "bool.assign");
            val = builder_.CreateZExt(nz, builder_.getInt32Ty(), "bool.i32");
        }
        builder_.CreateStore(val, info->alloca);
        return true;
    }

    if (auto idxAssign = dynamic_cast<const IndexAssignStmt*>(stmt)) {
        const LocalVarInfo* info = lookupVar(idxAssign->arrayName());
        if (info && info->dictVals) {
            llvm::Value* k = codegenExpr(idxAssign->indexExpr());
            llvm::Value* v = codegenExpr(idxAssign->valueExpr());
            if (!k || !v) return false;
            builder_.CreateCall(getOrCreateDictPutHelper(), {info->alloca, info->dictVals, info->setCount, k, v});
            return true;
        }
        if (!info || !info->arrayType) {
            diag_.error(idxAssign->location(), "Unknown array in codegen assignment: " + idxAssign->arrayName());
            return false;
        }
        llvm::Value* idxVal = codegenExpr(idxAssign->indexExpr());
        llvm::Value* val = codegenExpr(idxAssign->valueExpr());
        if (!idxVal || !val) return false;
        builder_.CreateCall(
            getOrCreateBoundsCheckHelper(),
            {idxVal, builder_.getInt32(static_cast<uint32_t>(info->arraySize))});
        llvm::Value* gep = builder_.CreateInBoundsGEP(
            info->arrayType,
            info->alloca,
            {builder_.getInt32(0), idxVal},
            "arr.storeptr"
        );
        builder_.CreateStore(val, gep);
        return true;
    }

    if (auto swapStmt = dynamic_cast<const SwapStmt*>(stmt)) {
        llvm::Value* ptrL = codegenSwapTargetPtr(swapStmt->lhs());
        llvm::Value* ptrR = codegenSwapTargetPtr(swapStmt->rhs());
        if (!ptrL || !ptrR) return false;
        llvm::Value* valL = builder_.CreateLoad(builder_.getInt32Ty(), ptrL, "swap.l");
        llvm::Value* valR = builder_.CreateLoad(builder_.getInt32Ty(), ptrR, "swap.r");
        builder_.CreateStore(valR, ptrL);
        builder_.CreateStore(valL, ptrR);
        return true;
    }

    if (auto ifStmt = dynamic_cast<const IfStmt*>(stmt)) {
        return codegenIfStmt(ifStmt);
    }

    if (auto whileStmt = dynamic_cast<const WhileStmt*>(stmt)) {
        return codegenWhileStmt(whileStmt);
    }

    if (auto forStmt = dynamic_cast<const ForRangeStmt*>(stmt)) {
        return codegenForRangeStmt(forStmt);
    }

    if (dynamic_cast<const BreakStmt*>(stmt)) {
        if (loopStack_.empty()) {
            diag_.error(stmt->location(), "Internal error: break outside loop in codegen");
            return false;
        }
        builder_.CreateBr(loopStack_.back().breakBB);
        return true;
    }

    if (dynamic_cast<const ContinueStmt*>(stmt)) {
        if (loopStack_.empty()) {
            diag_.error(stmt->location(), "Internal error: continue outside loop in codegen");
            return false;
        }
        builder_.CreateBr(loopStack_.back().continueBB);
        return true;
    }

    diag_.error(stmt->location(), "Unsupported statement kind in codegen");
    return false;
}

llvm::Value* LLVMCodegen::codegenExpr(const Expr* expr) {
    if (!expr) return nullptr;

    if (auto lit = dynamic_cast<const IntegerLiteral*>(expr)) {
        return builder_.getInt32(static_cast<int32_t>(lit->value()));
    }

    if (auto blit = dynamic_cast<const BoolLiteral*>(expr)) {
        return builder_.getInt32(blit->value() ? 1 : 0);
    }

    if (auto var = dynamic_cast<const VariableRef*>(expr)) {
        const LocalVarInfo* info = lookupVar(var->name());
        if (!info || !info->alloca) {
            diag_.error(var->location(), "Unknown variable reference in codegen: " + var->name());
            return nullptr;
        }
        return builder_.CreateLoad(builder_.getInt32Ty(), info->alloca, sanitizeLLVMName(var->name()));
    }

    if (auto idxExpr = dynamic_cast<const IndexExpr*>(expr)) {
        const LocalVarInfo* info = lookupVar(idxExpr->arrayName());
        if (info && info->dictVals) {
            llvm::Value* k = codegenExpr(idxExpr->indexExpr());
            if (!k) return nullptr;
            llvm::Value* n = builder_.CreateLoad(builder_.getInt32Ty(), info->setCount, "dict.n");
            return builder_.CreateCall(
                getOrCreateDictGetHelper(), {info->alloca, info->dictVals, n, k}, "dict.val");
        }
        if (!info || !info->arrayType) {
            diag_.error(idxExpr->location(), "Unknown array reference in codegen: " + idxExpr->arrayName());
            return nullptr;
        }
        llvm::Value* idxVal = codegenExpr(idxExpr->indexExpr());
        if (!idxVal) return nullptr;
        builder_.CreateCall(
            getOrCreateBoundsCheckHelper(),
            {idxVal, builder_.getInt32(static_cast<uint32_t>(info->arraySize))});
        llvm::Value* gep = builder_.CreateInBoundsGEP(
            info->arrayType,
            info->alloca,
            {builder_.getInt32(0), idxVal},
            "arr.elemptr"
        );
        return builder_.CreateLoad(builder_.getInt32Ty(), gep, "arr.elem");
    }

    if (auto unary = dynamic_cast<const UnaryExpr*>(expr)) {
        llvm::Value* val = codegenExpr(unary->operand());
        if (!val) return nullptr;
        switch (unary->op()) {
            case UnaryOp::Neg:
                return builder_.CreateNeg(val, "negtmp");
            case UnaryOp::Not: {
                llvm::Value* isZero = builder_.CreateICmpEQ(val, builder_.getInt32(0), "nottmp");
                return builder_.CreateZExt(isZero, builder_.getInt32Ty(), "noti32");
            }
        }
    }

    if (auto bin = dynamic_cast<const BinaryExpr*>(expr)) {
        // 短路邏輯運算 (and / or)
        if (bin->op() == BinaryOp::And || bin->op() == BinaryOp::Or) {
            llvm::Value* lhsVal = codegenExpr(bin->lhs());
            if (!lhsVal) return nullptr;
            llvm::Value* lhsBool = builder_.CreateICmpNE(lhsVal, builder_.getInt32(0), "lhsbool");
            llvm::BasicBlock* lhsBB = builder_.GetInsertBlock();
            llvm::Function* curFunc = lhsBB->getParent();

            llvm::BasicBlock* rhsBB = llvm::BasicBlock::Create(context_, "logic.rhs", curFunc);
            llvm::BasicBlock* mergeBB = llvm::BasicBlock::Create(context_, "logic.end");

            if (bin->op() == BinaryOp::And) {
                builder_.CreateCondBr(lhsBool, rhsBB, mergeBB);
            } else {
                builder_.CreateCondBr(lhsBool, mergeBB, rhsBB);
            }

            builder_.SetInsertPoint(rhsBB);
            llvm::Value* rhsVal = codegenExpr(bin->rhs());
            if (!rhsVal) {
                delete mergeBB;
                return nullptr;
            }
            llvm::Value* rhsBool = builder_.CreateICmpNE(rhsVal, builder_.getInt32(0), "rhsbool");
            llvm::Value* rhsI32 = builder_.CreateZExt(rhsBool, builder_.getInt32Ty(), "rhsi32");
            llvm::BasicBlock* rhsEndBB = builder_.GetInsertBlock();
            builder_.CreateBr(mergeBB);

            curFunc->insert(curFunc->end(), mergeBB);
            builder_.SetInsertPoint(mergeBB);
            llvm::PHINode* phi = builder_.CreatePHI(builder_.getInt32Ty(), 2, "logictmp");
            phi->addIncoming(builder_.getInt32(bin->op() == BinaryOp::And ? 0 : 1), lhsBB);
            phi->addIncoming(rhsI32, rhsEndBB);
            return phi;
        }

        llvm::Value* lhsVal = codegenExpr(bin->lhs());
        llvm::Value* rhsVal = codegenExpr(bin->rhs());
        if (!lhsVal || !rhsVal) return nullptr;

        switch (bin->op()) {
            case BinaryOp::Add:
                return builder_.CreateAdd(lhsVal, rhsVal, "addtmp");
            case BinaryOp::Sub:
                return builder_.CreateSub(lhsVal, rhsVal, "subtmp");
            case BinaryOp::Mul:
                return builder_.CreateMul(lhsVal, rhsVal, "multmp");
            case BinaryOp::Div: {
                auto* ci = llvm::dyn_cast<llvm::ConstantInt>(rhsVal);
                if (!ci || ci->isZero()) {
                    builder_.CreateCall(getOrCreateDivCheckHelper(), {rhsVal});
                }
                return builder_.CreateSDiv(lhsVal, rhsVal, "divtmp");
            }
            case BinaryOp::Mod: {
                auto* ci = llvm::dyn_cast<llvm::ConstantInt>(rhsVal);
                if (!ci || ci->isZero()) {
                    builder_.CreateCall(getOrCreateDivCheckHelper(), {rhsVal});
                }
                return builder_.CreateSRem(lhsVal, rhsVal, "modtmp");
            }
            case BinaryOp::Eq:
                return builder_.CreateZExt(builder_.CreateICmpEQ(lhsVal, rhsVal, "eqtmp"), builder_.getInt32Ty(), "booltmp");
            case BinaryOp::Neq:
                return builder_.CreateZExt(builder_.CreateICmpNE(lhsVal, rhsVal, "netmp"), builder_.getInt32Ty(), "booltmp");
            case BinaryOp::Lt:
                return builder_.CreateZExt(builder_.CreateICmpSLT(lhsVal, rhsVal, "lttmp"), builder_.getInt32Ty(), "booltmp");
            case BinaryOp::Le:
                return builder_.CreateZExt(builder_.CreateICmpSLE(lhsVal, rhsVal, "letmp"), builder_.getInt32Ty(), "booltmp");
            case BinaryOp::Gt:
                return builder_.CreateZExt(builder_.CreateICmpSGT(lhsVal, rhsVal, "gttmp"), builder_.getInt32Ty(), "booltmp");
            case BinaryOp::Ge:
                return builder_.CreateZExt(builder_.CreateICmpSGE(lhsVal, rhsVal, "getmp"), builder_.getInt32Ty(), "booltmp");
            case BinaryOp::And:
            case BinaryOp::Or:
                break;
        }
    }

    if (auto inExpr = dynamic_cast<const InExpr*>(expr)) {
        const LocalVarInfo* info = lookupVar(inExpr->setName());
        if (!info || !info->setCount) {
            diag_.error(inExpr->location(), "Unknown set reference in codegen: " + inExpr->setName());
            return nullptr;
        }
        llvm::Value* elemVal = codegenExpr(inExpr->elem());
        if (!elemVal) return nullptr;
        llvm::Value* n = builder_.CreateLoad(builder_.getInt32Ty(), info->setCount, "set.n");
        llvm::Value* idx = builder_.CreateCall(
            getOrCreateSetFindHelper(), {info->alloca, n, elemVal}, "set.idx");
        llvm::Value* found = builder_.CreateICmpSGE(idx, builder_.getInt32(0), "set.in");
        return builder_.CreateZExt(found, builder_.getInt32Ty(), "set.in.i32");
    }

    if (auto call = dynamic_cast<const CallExpr*>(expr)) {
        llvm::Function* calleeFunc = module_->getFunction(mangleFunctionName(call->callee()));
        if (!calleeFunc && (call->callee() == "#" || call->callee() == "\xe2\x88\x91" || call->callee() == "\xce\xbc") &&
            call->args().size() == 1) {
            const std::string& name = call->callee();
            const auto* target = dynamic_cast<const VariableRef*>(call->args()[0].get());
            const LocalVarInfo* info = target ? lookupVar(target->name()) : nullptr;
            if (name == "#") {
                if (info && info->setCount) {
                    return builder_.CreateLoad(builder_.getInt32Ty(), info->setCount, "set.len");
                }
                if (info && info->arrayType) {
                    return builder_.getInt32(static_cast<uint32_t>(info->arraySize));
                }
            } else {
                const bool isSum = (name == "\xe2\x88\x91");
                llvm::Function* helper = isSum
                    ? getOrCreateSumHelper()
                    : getOrCreateAvgHelper();
                const std::string resName = isSum ? "sum.res" : "avg.res";
                if (info && info->setCount) {
                    llvm::Value* n = builder_.CreateLoad(builder_.getInt32Ty(), info->setCount, "col.n");
                    // Dictionary 統計值 (dictVals)；Set 統計元素 (alloca)
                    llvm::Value* dataPtr = info->dictVals ? info->dictVals : info->alloca;
                    return builder_.CreateCall(helper, {dataPtr, n}, resName);
                }
                if (info && info->arrayType) {
                    llvm::Value* n = builder_.getInt32(static_cast<uint32_t>(info->arraySize));
                    return builder_.CreateCall(helper, {info->alloca, n}, resName);
                }
            }
            diag_.error(call->location(), "'" + name + "' requires an array, set, or dictionary in codegen");
            return nullptr;
        }
        if (!calleeFunc) {
            diag_.error(call->location(), "Unknown function referenced in codegen: " + call->callee());
            return nullptr;
        }

        std::vector<llvm::Value*> argsV;
        for (const auto& arg : call->args()) {
            llvm::Value* v = codegenExpr(arg.get());
            if (!v) return nullptr;
            argsV.push_back(v);
        }

        return builder_.CreateCall(calleeFunc, argsV, "calltmp");
    }

    diag_.error(expr->location(), "Unsupported expression kind in codegen");
    return nullptr;
}

bool LLVMCodegen::verify() const {
    std::string errStr;
    llvm::raw_string_ostream errStream(errStr);
    if (llvm::verifyModule(*module_, &errStream)) {
        diag_.error(SourceLocation("", 0, 0), "LLVM module verification failed: " + errStr);
        return false;
    }
    return true;
}

void LLVMCodegen::dump(llvm::raw_ostream& os) const {
    module_->print(os, nullptr);
}

bool LLVMCodegen::emitLLVMIR(const std::string& outputPath) const {
    std::error_code ec;
    llvm::raw_fd_ostream dest(outputPath, ec, llvm::sys::fs::OF_None);
    if (ec) {
        diag_.error(SourceLocation("", 0, 0), "Could not open file for writing LLVM IR: " + ec.message());
        return false;
    }
    module_->print(dest, nullptr);
    dest.flush();
    return true;
}

} // namespace minifun
