// Compiler — 문장 컴파일 (Phase 3 분할: 코어·표현식은 compiler.cpp / compiler_expr.cpp 참조)
#include "runtime/case_bound.h"
#include "runtime/runtime_exception.h"
#include "runtime/type_match.h"
#include "syntax/ast/generator.h"
#include "vm/compiler.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>

using namespace std;


void Compiler::compileStatement(Statement* stmt) {
    if (current->isUnreachable) return;
    if (stmt->line > 0) {
        chunk().currentLine = stmt->line;
    }

    if (auto* s = dynamic_cast<ExpressionStatement*>(stmt)) {
        compileExpression(s->expression.get());
        chunk().emitOp(OpCode::OP_POP, 0);
        return;
    }
    if (auto* s = dynamic_cast<InitializationStatement*>(stmt)) {
        compileInitialization(s);
        return;
    }
    if (auto* s = dynamic_cast<UnpackStatement*>(stmt)) {
        compileUnpack(s);
        return;
    }
    if (auto* s = dynamic_cast<AssignmentStatement*>(stmt)) {
        compileAssignment(s);
        return;
    }
    if (auto* s = dynamic_cast<CompoundAssignmentStatement*>(stmt)) {
        compileCompoundAssignment(s);
        return;
    }
    if (auto* s = dynamic_cast<ReturnStatement*>(stmt)) {
        compileReturn(s);
        return;
    }
    if (auto* s = dynamic_cast<IfStatement*>(stmt)) {
        compileIf(s);
        return;
    }
    if (auto* s = dynamic_cast<WhileStatement*>(stmt)) {
        compileWhile(s);
        return;
    }
    if (auto* s = dynamic_cast<ForEachStatement*>(stmt)) {
        compileForEach(s);
        return;
    }
    if (auto* s = dynamic_cast<ForRangeStatement*>(stmt)) {
        compileForRange(s);
        return;
    }
    if (dynamic_cast<BreakStatement*>(stmt)) {
        if (!current->loops.empty()) {
            auto& loop = current->loops.back();
            emitLeaveToLoop(loop);
            size_t jumpOffset = chunk().emitJump(OpCode::OP_JUMP, 0);
            loop.breakJumps.push_back(jumpOffset);
            current->isUnreachable = true;
        }
        return;
    }
    if (dynamic_cast<ContinueStatement*>(stmt)) {
        if (!current->loops.empty()) {
            auto& loop = current->loops.back();
            emitLeaveToLoop(loop);
            if (loop.continueTarget != 0) {
                // For for-range loops, we need a forward jump to the increment section
                size_t jumpOffset = chunk().emitJump(OpCode::OP_JUMP, 0);
                loop.continueJumps.push_back(jumpOffset);
            } else {
                // For while/foreach loops, jump back to loop start
                chunk().emitLoop(loop.loopStart, 0);
            }
            current->isUnreachable = true;
        }
        return;
    }
    if (auto* s = dynamic_cast<FunctionStatement*>(stmt)) {
        compileFunction(s);
        return;
    }
    if (auto* s = dynamic_cast<ClassStatement*>(stmt)) {
        compileClass(s);
        return;
    }
    if (auto* s = dynamic_cast<MatchStatement*>(stmt)) {
        compileMatch(s);
        return;
    }
    if (auto* s = dynamic_cast<TryCatchStatement*>(stmt)) {
        compileTryCatch(s);
        return;
    }
    if (auto* s = dynamic_cast<ImportStatement*>(stmt)) {
        compileImport(s);
        return;
    }
    if (auto* s = dynamic_cast<MemberAssignmentStatement*>(stmt)) {
        compileMemberAssignment(s);
        return;
    }
    if (auto* s = dynamic_cast<IndexAssignmentStatement*>(stmt)) {
        compileIndexAssignment(s);
        return;
    }
    if (auto* s = dynamic_cast<YieldStatement*>(stmt)) {
        compileYield(s);
        return;
    }
    if (auto* s = dynamic_cast<BlockStatement*>(stmt)) {
        compileBlock(s);
        return;
    }
}


void Compiler::compileInitialization(InitializationStatement* stmt) {
    long long line = stmt->type ? stmt->type->line : 0;
    if (current->scopeDepth == 0) {
        chunk().emitOpAndUint16(OpCode::OP_DECLARE_GLOBAL, identifierConstant(stmt->name), line);
    } else if (isDeclaredInScope(stmt->name)) {
        throw RuntimeException(assignment_error::kRedeclared + stmt->name, line);
    }
    compileExpression(stmt->value.get());

    // 선언 타입 검사 (런타임 일관성 D1) — 타입명 상수 + Optional 표기('?')
    const string typeName = declaredTypeName(stmt->type, stmt->isOptional);
    emitDeclCheck(typeName, stmt->name, valueSourceOf(stmt->value.get()), line);

    if (current->scopeDepth > 0) {
        declareLocal(stmt->name, typeName);
    } else {
        uint16_t nameIdx = identifierConstant(stmt->name);
        chunk().emitOpAndUint16(OpCode::OP_DEFINE_GLOBAL, nameIdx, line);
    }
}


// 값을 이름 없는 지역 변수에 두고 원소를 하나씩 꺼내 담는다.
void Compiler::compileUnpack(UnpackStatement* stmt) {
    compileExpression(stmt->value.get());
    chunk().emitOpAndUint16(OpCode::OP_UNPACK,
        CompiledFunction::checkedOperand(stmt->targets.size(), "한 번에 담을 수 있는 자리는 65535개까지입니다."), 0);
    current->unpackedSlot   = declareLocal("");
    const auto localsBefore = current->locals.size();
    for (const auto& target : stmt->targets) {
        compileStatement(target.get());
    }
    // 뒤에 새 지역 변수가 쌓였으면 블록이 끝날 때 함께 치운다.
    if (current->locals.size() == localsBefore) {
        emitDiscardLocals(localsBefore - 1, 0);
        current->locals.pop_back();
    }
}


void Compiler::compileAssignment(AssignmentStatement* stmt) {
    compileExpression(stmt->value.get());
    storeVariable(stmt->name, valueSourceOf(stmt->value.get()), 0);
}


void Compiler::compileMemberAssignment(MemberAssignmentStatement* stmt) {
    auto* target         = dynamic_cast<IdentifierExpression*>(stmt->object.get());
    const bool isSelf    = target && target->name == "자기";
    const uint16_t field = identifierConstant(stmt->member);

    compileExpression(stmt->object.get());
    if (stmt->op) {
        chunk().emitOp(OpCode::OP_DUP, 0);
        chunk().emitOpAndUint16(OpCode::OP_GET_MEMBER, field, 0);
    } else if (!isSelf) {
        // 새 필드는 클래스 안에서 '자기'로만 만들 수 있다. 밖에서는 있는 필드인지 먼저 읽어 본다.
        chunk().emitOp(OpCode::OP_DUP, 0);
        chunk().emitOpAndUint16(OpCode::OP_GET_MEMBER, field, 0);
        chunk().emitOp(OpCode::OP_POP, 0);
    }
    compileExpression(stmt->value.get());
    if (stmt->op) {
        emitCompoundOperator(*stmt->op);
    }
    chunk().emitOpAndUint16(OpCode::OP_SET_MEMBER, field, 0);
    chunk().emitByte(static_cast<uint8_t>(stmt->op ? ValueSource::Plain : valueSourceOf(stmt->value.get())), 0);
    chunk().emitOp(OpCode::OP_POP, 0);
}


void Compiler::compileIndexAssignment(IndexAssignmentStatement* stmt) {
    compileExpression(stmt->collection.get());
    compileExpression(stmt->index.get());
    if (stmt->op) {
        chunk().emitOp(OpCode::OP_DUP2, 0);
        chunk().emitOp(OpCode::OP_INDEX_GET, 0);
    }
    compileExpression(stmt->value.get());
    if (stmt->op) {
        emitCompoundOperator(*stmt->op);
    }
    chunk().emitOp(OpCode::OP_INDEX_SET, 0);
    chunk().emitOp(OpCode::OP_POP, 0);
}


void Compiler::emitCompoundOperator(const Token& op) {
    switch (op.type) {
    case TokenType::PLUS_ASSIGN:
        chunk().emitOp(OpCode::OP_ADD, op.line);
        break;
    case TokenType::MINUS_ASSIGN:
        chunk().emitOp(OpCode::OP_SUB, op.line);
        break;
    case TokenType::ASTERISK_ASSIGN:
        chunk().emitOp(OpCode::OP_MUL, op.line);
        break;
    case TokenType::SLASH_ASSIGN:
        chunk().emitOp(OpCode::OP_DIV, op.line);
        break;
    case TokenType::PERCENT_ASSIGN:
        chunk().emitOp(OpCode::OP_MOD, op.line);
        break;
    default:
        break;
    }
}


void Compiler::compileCompoundAssignment(CompoundAssignmentStatement* stmt) {
    long long line = stmt->op ? stmt->op->line : 0;

    // 현재 값 로드
    compileIdentifier(stmt->name, line);

    // 우항 컴파일
    compileExpression(stmt->value.get());

    emitCompoundOperator(*stmt->op);
    storeVariable(stmt->name, ValueSource::Plain, line);
}


// 스택 맨 위의 값을 선언된 타입과 대조한 뒤 변수에 넣고 치운다.
void Compiler::storeVariable(const string& name, ValueSource source, long long line) {
    const string typeName = declaredTypeOf(current, name);
    const int slot        = resolveLocal(current, name);
    const int upvalue     = slot == -1 ? resolveUpvalue(current, name) : -1;
    // 타입을 모르는 전역 변수는 가져온 파일의 것일 수 있어 실행할 때 확인한다.
    if (!typeName.empty() || (slot == -1 && upvalue == -1)) {
        emitDeclCheck(typeName, name, source, line);
    }
    if (slot != -1) {
        chunk().emitOpAndUint16(OpCode::OP_SET_LOCAL, static_cast<uint16_t>(slot), line);
    } else if (upvalue != -1) {
        chunk().emitOpAndUint16(OpCode::OP_SET_UPVALUE, static_cast<uint16_t>(upvalue), line);
    } else {
        chunk().emitOpAndUint16(OpCode::OP_SET_GLOBAL, identifierConstant(name), line);
    }
    chunk().emitOp(OpCode::OP_POP, line);
}


void Compiler::emitDeclCheck(const string& typeName, const string& name, ValueSource source, long long line) {
    chunk().emitOpAndUint16(OpCode::OP_DECL_CHECK, identifierConstant(typeName), line);
    chunk().emitUint16(identifierConstant(name), line);
    chunk().emitByte(static_cast<uint8_t>(source), line);
}


void Compiler::emitRangePartCheck(RangePart part, long long line) {
    chunk().emitOp(OpCode::OP_RANGE_PART_CHECK, line);
    chunk().emitByte(static_cast<uint8_t>(part), line);
}


string Compiler::declaredTypeName(const shared_ptr<Token>& type, bool optional) {
    return type ? type->text + (optional ? "?" : "") : "";
}


// 변수가 선언된 타입 이름. 타입 없이 생긴 이름(오류 변수, 다른 파일의 전역)은 빈 문자열이다.
string Compiler::declaredTypeOf(CompilerState* state, const string& name) {
    for (; state; state = state->enclosing) {
        if (int slot = resolveLocal(state, name); slot != -1) {
            return state->locals[slot].typeName;
        }
    }
    auto global = globalTypes.find(name);
    return global == globalTypes.end() ? "" : global->second;
}


bool Compiler::isDeclaredInScope(const string& name) const {
    return any_of(current->locals.begin(), current->locals.end(),
        [&](const Local& local) { return local.depth == current->scopeDepth && local.name == name; });
}


// 블록 안에 선언한 함수는 그 블록의 지역 변수다. 서로를, 그리고 자기 자신을 부를 수 있도록 자리를 먼저 잡아 둔다.
void Compiler::compileStatements(const vector<shared_ptr<Statement>>& statements) {
    for (const auto& statement : statements) {
        auto* function = dynamic_cast<FunctionStatement*>(statement.get());
        if (function && !isDeclaredInScope(function->name)) {
            chunk().emitOp(OpCode::OP_NULL, 0);
            declareLocal(function->name);
        }
    }
    for (const auto& statement : statements) {
        compileStatement(statement.get());
    }
}


void Compiler::compileBlock(BlockStatement* stmt) {
    beginScope();
    current->isUnreachable = false;
    compileStatements(stmt->statements);
    endScope(0);
}


void Compiler::compileIf(IfStatement* stmt) {
    compileExpression(stmt->condition.get());

    size_t elseJump = chunk().emitJump(OpCode::OP_JUMP_IF_FALSE, 0);

    compileBlock(stmt->consequence.get());

    if (stmt->then) {
        size_t endJump = chunk().emitJump(OpCode::OP_JUMP, 0);
        chunk().patchJump(elseJump);
        compileBlock(stmt->then.get());
        chunk().patchJump(endJump);
    } else {
        chunk().patchJump(elseJump);
    }
    current->isUnreachable = false;
}


void Compiler::compileWhile(WhileStatement* stmt) {
    size_t loopStart = chunk().code.size();
    current->loops.push_back({loopStart, 0, {}, {}, current->locals.size(), current->tryDepth});

    compileExpression(stmt->condition.get());
    size_t exitJump = chunk().emitJump(OpCode::OP_JUMP_IF_FALSE, 0);

    beginScope();
    current->isUnreachable = false;
    compileStatements(stmt->body->statements);
    endScope(0);
    current->isUnreachable = false;

    chunk().emitLoop(loopStart, stmt->condition->line);
    chunk().patchJump(exitJump);

    // break 점프 패치
    auto& loop = current->loops.back();
    for (auto offset : loop.breakJumps) {
        chunk().patchJump(offset);
    }
    current->loops.pop_back();
}


void Compiler::compileForEach(ForEachStatement* stmt) {
    // iterable을 스택에 로드
    compileExpression(stmt->iterable.get());
    chunk().emitOp(OpCode::OP_ITER_INIT, 0);

    // 이터레이터를 로컬로 저장
    beginScope();
    uint16_t iterSlot = declareLocal("__iter__");
    (void)iterSlot;

    size_t loopStart = chunk().code.size();
    current->loops.push_back({loopStart, 0, {}, {}, current->locals.size(), current->tryDepth});

    size_t exitJump = chunk().emitJump(OpCode::OP_ITER_NEXT, 0);

    chunk().emitOp(OpCode::OP_ITER_VALUE, 0);
    // 원소 타입 검사 (런타임 일관성 D5 — evaluator의 per-element typeCheck와 합치)
    if (stmt->elementType) {
        emitDeclCheck(declaredTypeName(stmt->elementType, stmt->elementOptional), stmt->elementName,
            ValueSource::Iteration, stmt->elementType->line);
    }
    beginScope();
    declareLocal(stmt->elementName, declaredTypeName(stmt->elementType, stmt->elementOptional));

    current->isUnreachable = false;
    compileStatements(stmt->body->statements);
    endScope(0);
    current->isUnreachable = false;

    chunk().emitLoop(loopStart, 0);
    chunk().patchJump(exitJump);

    auto& loop = current->loops.back();
    for (auto offset : loop.breakJumps) {
        chunk().patchJump(offset);
    }
    current->loops.pop_back();

    endScope(0);
}


void Compiler::compileForRange(ForRangeStatement* stmt) {
    // 반복 정수 i = start 부터 end 까지:
    beginScope();

    // 시작값을 로컬로 저장 (루프 변수)
    compileExpression(stmt->startExpr.get());
    emitRangePartCheck(RangePart::Start, stmt->varType ? stmt->varType->line : 0);
    // 끝과 간격을 계산하는 동안은 이름을 비워 둔다. 같은 이름의 바깥 변수를 쓸 수 있게 한다.
    uint16_t varSlot = declareLocal("", "정수");

    // 종료값을 로컬로 저장
    compileExpression(stmt->endExpr.get());
    emitRangePartCheck(RangePart::End, stmt->varType ? stmt->varType->line : 0);
    declareLocal("__end__");
    if (stmt->stepExpr) {
        compileExpression(stmt->stepExpr.get());
        emitRangePartCheck(RangePart::Step, 0);
        declareLocal("__step__");
    }

    current->locals[varSlot].name = stmt->varName;
    current->function->localNames.push_back(stmt->varName);

    size_t loopStart = chunk().code.size();
    // continueTarget = 1 is a sentinel meaning "use continueJumps for forward patching"
    current->loops.push_back({loopStart, 1, {}, {}, current->locals.size(), current->tryDepth});

    if (stmt->stepExpr) {
        chunk().emitOpAndUint16(OpCode::OP_RANGE_CONTINUES, varSlot, 0);
        chunk().emitByte(stmt->includesEnd ? 1 : 0, 0);
    } else {
        chunk().emitOpAndUint16(OpCode::OP_GET_LOCAL, varSlot, 0);
        chunk().emitOpAndUint16(OpCode::OP_GET_LOCAL, static_cast<uint16_t>(varSlot + 1), 0);
        chunk().emitOp(stmt->includesEnd ? OpCode::OP_LESS_EQUAL : OpCode::OP_LESS, 0);
    }
    size_t exitJump = chunk().emitJump(OpCode::OP_JUMP_IF_FALSE, 0);

    // 본문
    beginScope();
    current->isUnreachable = false;
    compileStatements(stmt->body->statements);
    endScope(0);
    current->isUnreachable = false;

    // continue 점프 패치: continue는 여기(증분 단계)로 점프해야 함
    auto& loop = current->loops.back();
    for (auto offset : loop.continueJumps) {
        chunk().patchJump(offset);
    }

    // 이번 바퀴에서 만든 클로저가 반복 변수를 잡았으면 값을 떼어 준다. 다음 바퀴가 바꾸는 변수와 따로 논다.
    if (current->locals[varSlot].isCaptured) {
        chunk().emitOpAndUint16(OpCode::OP_CLOSE_UPVALUES, varSlot, 0);
    }

    // i += 간격
    chunk().emitOpAndUint16(OpCode::OP_GET_LOCAL, varSlot, 0);
    if (stmt->stepExpr) {
        chunk().emitOpAndUint16(OpCode::OP_GET_LOCAL, static_cast<uint16_t>(varSlot + 2), 0);
    } else {
        emitConstant(make_shared<Integer>(1), 0);
    }
    chunk().emitOp(OpCode::OP_ADD, stmt->line);
    chunk().emitOpAndUint16(OpCode::OP_SET_LOCAL, varSlot, 0);
    chunk().emitOp(OpCode::OP_POP, 0); // SET_LOCAL이 남긴 값 정리

    chunk().emitLoop(loopStart, 0);
    chunk().patchJump(exitJump);

    // break 점프 패치
    for (auto offset : loop.breakJumps) {
        chunk().patchJump(offset);
    }
    current->loops.pop_back();

    endScope(0);
}


void Compiler::compileReturn(ReturnStatement* stmt) {
    if (current->isConstructor) {
        compileIdentifier("자기", 0);
    } else {
        compileExpression(stmt->expression.get());
    }
    chunk().emitOp(OpCode::OP_RETURN, 0);
    current->isUnreachable = true;
}


CompilerState Compiler::beginFunction(const string& name, CompilerState* enclosing) {
    CompilerState state;
    state.function             = make_shared<CompiledFunction>();
    state.function->name       = name;
    state.function->source     = source;
    state.function->ownerClass = currentClass;
    state.scopeDepth           = 1;
    state.enclosing            = enclosing;
    if (enclosing) {
        state.function->localNames = enclosing->function->localNames;
    }
    return state;
}


void Compiler::declareParameters(const vector<shared_ptr<IdentifierExpression>>& parameters,
    const vector<shared_ptr<Token>>& types, const vector<bool>& optionals) {
    auto& fn = chunk();
    fn.arity = static_cast<int>(parameters.size());
    fn.paramTypeChecks.assign(parameters.size(), ObjectType::NULL_OBJ);
    fn.paramTypeNames.assign(parameters.size(), "");
    fn.paramOptionals.assign(parameters.size(), false);
    for (size_t i = 0; i < parameters.size(); i++) {
        if (i < optionals.size()) {
            fn.paramOptionals[i] = optionals[i];
        }
        declareLocal(
            parameters[i]->name, declaredTypeName(i < types.size() ? types[i] : nullptr, fn.paramOptionals[i]));
        if (i >= types.size() || !types[i]) {
            continue;
        }
        fn.paramTypeChecks[i] = tokenTypeToObjectType(types[i]->type);
        if (fn.paramTypeChecks[i] == ObjectType::NULL_OBJ) {
            fn.paramTypeNames[i] = types[i]->text;
        }
    }
}


static bool fitsDeclaredType(const Object& value, const string& typeName) {
    const bool optional = typeName.ends_with('?');
    if (value.type == ObjectType::NULL_OBJ) {
        return optional;
    }
    return matchesTypeName(value, optional ? typeName.substr(0, typeName.size() - 1) : typeName);
}


// 타입에 맞는 리터럴 기본값은 값으로 굳혀 VM이 바로 채운다. 그 밖의 식은 함수 앞머리에서 계산하므로 호출할 때마다 새로 만들고,
// 바깥 변수와 앞에 적은 매개변수를 쓸 수 있다.
void Compiler::compileDefaultValues(const vector<shared_ptr<Expression>>& defaults) {
    auto& fn = chunk();
    fn.defaultValues.resize(fn.arity);
    const size_t firstSlot = current->locals.size() - static_cast<size_t>(fn.arity);
    for (size_t i = 0; i < defaults.size(); i++) {
        if (!defaults[i]) {
            fn.defaultCount = 0; // 뒤에 꼭 넘겨야 하는 매개변수가 있으면 앞의 기본값은 쓰이지 않는다
            continue;
        }
        fn.defaultCount++;
        const auto slot = static_cast<uint16_t>(firstSlot + i);
        const auto literal = literalValue(defaults[i].get());
        if (literal && fitsDeclaredType(*literal, current->locals[slot].typeName)) {
            fn.defaultValues[i] = literal;
            continue;
        }

        chunk().emitOpAndUint16(OpCode::OP_JUMP_IF_PASSED, slot, defaults[i]->line);
        chunk().emitByte(0xff, 0);
        chunk().emitByte(0xff, 0);
        const size_t skip = chunk().code.size() - 2;

        // 자기 자신과 뒤의 매개변수는 아직 값이 없으므로, 같은 이름을 바깥에서 찾도록 잠시 가린다.
        vector<string> hidden;
        for (size_t k = slot; k < current->locals.size(); k++) {
            hidden.push_back(std::exchange(current->locals[k].name, ""));
        }
        compileExpression(defaults[i].get());
        for (size_t k = slot; k < current->locals.size(); k++) {
            current->locals[k].name = hidden[k - slot];
        }
        if (const string& typeName = current->locals[slot].typeName; !typeName.empty()) {
            emitDeclCheck(
                typeName, current->locals[slot].name, valueSourceOf(defaults[i].get()), defaults[i]->line);
        }
        chunk().emitOpAndUint16(OpCode::OP_SET_LOCAL, slot, 0);
        chunk().emitOp(OpCode::OP_POP, 0);
        chunk().patchJump(skip);
    }
}


shared_ptr<Object> Compiler::literalValue(Expression* expr) {
    if (auto* integer = dynamic_cast<IntegerLiteral*>(expr)) {
        return make_shared<Integer>(integer->value);
    }
    if (auto* real = dynamic_cast<FloatLiteral*>(expr)) {
        return make_shared<Float>(real->value);
    }
    if (auto* text = dynamic_cast<StringLiteral*>(expr)) {
        return make_shared<String>(text->value);
    }
    if (auto* boolean = dynamic_cast<BooleanLiteral*>(expr)) {
        return make_shared<Boolean>(boolean->value);
    }
    if (dynamic_cast<NullLiteral*>(expr)) {
        return make_shared<Null>();
    }
    return nullptr;
}


void Compiler::setReturnType(const shared_ptr<Token>& type, bool optional) {
    if (type) {
        chunk().returnTypeCheck = tokenTypeToObjectType(type->type);
        if (chunk().returnTypeCheck == ObjectType::NULL_OBJ) {
            chunk().returnTypeName = type->text;
        }
    }
    chunk().returnTypeOptional = optional;
}


void Compiler::compileFunctionBody(FunctionStatement* stmt) {
    compileDefaultValues(stmt->defaultValues);
    setReturnType(stmt->returnType, stmt->returnTypeOptional);
    chunk().hasYield = containsYield(stmt->body.get());
    compileStatements(stmt->body->statements);
    if (!stmt->body->statements.empty()) {
        chunk().currentLine = stmt->body->statements.back()->line;
    }
    chunk().emitOp(OpCode::OP_NULL, 0);
    chunk().emitOp(OpCode::OP_RETURN, 0);
    chunk().localCount = static_cast<int>(current->locals.size());
}


// 바깥 변수를 잡은 함수는 실행 때 OP_CLOSURE로 묶고, 아니면 상수로 둔다.
void Compiler::emitFunctionValue(const CompilerState& state) {
    uint16_t constIdx = chunk().addConstant(state.function);
    if (state.upvalues.empty()) {
        chunk().emitOpAndUint16(OpCode::OP_CONSTANT, constIdx, 0);
        return;
    }
    if (state.upvalues.size() > 255) {
        throw RuntimeException("안쪽 함수 하나가 쓸 수 있는 바깥 변수는 255개까지입니다.", chunk().currentLine);
    }
    chunk().emitOpAndUint16(OpCode::OP_CLOSURE, constIdx, 0);
    chunk().emitByte(static_cast<uint8_t>(state.upvalues.size()), 0);
    for (auto& upvalue : state.upvalues) {
        chunk().emitByte(upvalue.isLocal ? 1 : 0, 0);
        chunk().emitByte(static_cast<uint8_t>((upvalue.index >> 8) & 0xff), 0);
        chunk().emitByte(static_cast<uint8_t>(upvalue.index & 0xff), 0);
    }
}


void Compiler::compileFunction(FunctionStatement* stmt) {
    CompilerState* enclosing = current;
    CompilerState state      = beginFunction(stmt->name, enclosing);

    current = &state;
    declareParameters(stmt->parameters, stmt->parameterTypes, stmt->parameterOptionals);
    compileFunctionBody(stmt);
    current = enclosing;

    emitFunctionValue(state);
    if (current->scopeDepth > 0) {
        chunk().emitOpAndUint16(OpCode::OP_SET_LOCAL, static_cast<uint16_t>(resolveLocal(current, stmt->name)), 0);
        chunk().emitOp(OpCode::OP_POP, 0);
        return;
    }
    chunk().emitOpAndUint16(OpCode::OP_DEFINE_GLOBAL, identifierConstant(stmt->name), 0);
}


shared_ptr<CompiledFunction> Compiler::compileFieldDefault(const ClassStatement& stmt, size_t index) {
    CompilerState* enclosing = current;
    const string& field      = stmt.fieldNames[index];
    auto* value              = stmt.fieldDefaults[index].get();
    CompilerState state      = beginFunction(stmt.name + "." + field, nullptr);

    current             = &state;
    chunk().currentLine = stmt.fieldTypes[index]->line;
    declareLocal("자기");
    compileIdentifier("자기", 0);
    compileExpression(value);
    chunk().emitOpAndUint16(OpCode::OP_SET_MEMBER, identifierConstant(field), 0);
    chunk().emitByte(static_cast<uint8_t>(valueSourceOf(value)), 0);
    chunk().emitOp(OpCode::OP_RETURN, 0);
    chunk().localCount = static_cast<int>(current->locals.size());
    current            = enclosing;
    return state.function;
}


shared_ptr<CompiledFunction> Compiler::compileConstructor(ClassStatement* stmt) {
    CompilerState* enclosing = current;
    CompilerState state      = beginFunction(stmt->name + ".생성", nullptr);

    state.isConstructor = true;
    current             = &state;
    declareLocal("자기");
    declareParameters(stmt->constructorParams, stmt->constructorParamTypes, stmt->constructorParamOptionals);
    compileDefaultValues(stmt->constructorDefaults);
    compileStatements(stmt->constructorBody->statements);
    compileIdentifier("자기", 0);
    chunk().emitOp(OpCode::OP_RETURN, 0);
    chunk().localCount = static_cast<int>(current->locals.size());
    current            = enclosing;
    return state.function;
}


shared_ptr<CompiledFunction> Compiler::compileMethod(FunctionStatement* stmt, const string& className) {
    CompilerState* enclosing = current;
    CompilerState state      = beginFunction(className + "." + stmt->name, nullptr);

    current = &state;
    declareLocal("자기");
    declareParameters(stmt->parameters, stmt->parameterTypes, stmt->parameterOptionals);
    compileFunctionBody(stmt);
    current = enclosing;
    return state.function;
}


void Compiler::compileClass(ClassStatement* stmt) {
    auto classDef        = make_shared<CompiledClassDef>();
    classDef->name       = stmt->name;
    classDef->fieldNames = stmt->fieldNames;
    classDef->fieldTypes = stmt->fieldTypes;
    classDef->declareFields(*stmt);
    classDef->parentName = stmt->parentName; // 부모 정의는 VM이 실행 중에 찾는다

    auto enclosingClass = currentClass;
    currentClass        = classDef;
    for (size_t i = 0; i < stmt->fieldNames.size(); i++) {
        const string& name = stmt->fieldNames[i];
        std::erase_if(classDef->compiledFieldDefaults, [&](const auto& earlier) { return earlier.field == name; });
        classDef->compiledFieldDefaults.push_back(
            {name, stmt->fieldDefaults[i] ? compileFieldDefault(*stmt, i) : nullptr});
    }
    if (stmt->constructorBody) {
        classDef->compiledConstructor = compileConstructor(stmt);
    }
    for (auto& method : stmt->methods) {
        classDef->compiledMethods[method->name] = compileMethod(method.get(), stmt->name);
    }
    currentClass = enclosingClass;

    chunk().emitOpAndUint16(OpCode::OP_CONSTANT, chunk().addConstant(classDef), 0);
    chunk().emitOpAndUint16(OpCode::OP_DEFINE_GLOBAL, identifierConstant(stmt->name), 0);
}


void Compiler::compileMatch(MatchStatement* stmt) {
    compileExpression(stmt->subject.get());

    vector<size_t> endJumps;

    for (size_t i = 0; i < stmt->caseValues.size(); i++) {
        auto* caseExpr = stmt->caseValues[i].get();

        // 범위 패턴: 경우 1~5:
        if (auto* rangePattern = dynamic_cast<RangePatternExpression*>(caseExpr)) {
            chunk().emitOp(OpCode::OP_DUP, 0); // subject 복사
            compileExpression(rangePattern->start.get());
            compileExpression(rangePattern->end.get());
            chunk().emitOp(OpCode::OP_RANGE_CHECK, rangePattern->line);
        }
        // 경계 패턴: 경우 5 이상:
        else if (auto* boundPattern = dynamic_cast<BoundPatternExpression*>(caseExpr)) {
            chunk().emitOp(OpCode::OP_DUP, 0); // subject 복사
            compileExpression(boundPattern->value.get());
            chunk().emitOp(OpCode::OP_BOUND_CHECK, boundPattern->line);
            chunk().emitByte(static_cast<uint8_t>(caseBoundOf(boundPattern->op)), boundPattern->line);
        }
        // 타입 패턴: 경우 정수:
        else if (auto* typePattern = dynamic_cast<TypePatternExpression*>(caseExpr)) {
            chunk().emitOp(OpCode::OP_DUP, 0); // subject 복사
            // 타입 이름을 상수로 저장
            string typeName = typePattern->typeToken->text;
            uint16_t idx = chunk().addConstant(make_shared<String>(typeName));
            chunk().emitOpAndUint16(OpCode::OP_TYPE_CHECK, idx, 0);
        }
        // 일반 값 매칭
        else {
            chunk().emitOp(OpCode::OP_DUP, 0); // subject 복사
            compileExpression(caseExpr);
            chunk().emitOp(OpCode::OP_CASE_EQUAL, 0);
        }

        // 조건 가드: 만약 조건
        size_t skipJump;
        if (i < stmt->caseGuards.size() && stmt->caseGuards[i]) {
            // 패턴이 매칭되지 않으면 가드를 건너뜀
            size_t guardSkip = chunk().emitJump(OpCode::OP_JUMP_IF_FALSE, 0);

            // 가드 조건 평가
            compileExpression(stmt->caseGuards[i].get());
            // 가드 결과로 점프 결정
            skipJump = chunk().emitJump(OpCode::OP_JUMP_IF_FALSE, 0);

            // guardSkip은 가드 실패 시와 같은 곳으로 점프해야 함
            // 하지만 OP_JUMP_IF_FALSE가 false를 pop하므로, guardSkip 점프 시 false를 push해야 함
            // 대신 다른 접근: guardSkip을 별도의 위치로 점프시키고, 거기서 false를 push
            size_t jumpToBody = chunk().emitJump(OpCode::OP_JUMP, 0);

            chunk().patchJump(guardSkip);
            // 패턴 불일치 -> 다음 case로
            size_t jumpToNext = chunk().emitJump(OpCode::OP_JUMP, 0);

            chunk().patchJump(skipJump);
            // 가드 불일치 -> 다음 case로
            size_t jumpToNext2 = chunk().emitJump(OpCode::OP_JUMP, 0);

            chunk().patchJump(jumpToBody);
            // case body
            chunk().emitOp(OpCode::OP_POP, 0); // subject 제거
            compileBlock(stmt->caseBodies[i].get());
            endJumps.push_back(chunk().emitJump(OpCode::OP_JUMP, 0));

            chunk().patchJump(jumpToNext);
            chunk().patchJump(jumpToNext2);
        } else {
            skipJump = chunk().emitJump(OpCode::OP_JUMP_IF_FALSE, 0);

            chunk().emitOp(OpCode::OP_POP, 0); // subject 제거
            compileBlock(stmt->caseBodies[i].get());
            endJumps.push_back(chunk().emitJump(OpCode::OP_JUMP, 0));

            chunk().patchJump(skipJump);
        }
    }

    // default
    chunk().emitOp(OpCode::OP_POP, 0); // subject 제거
    if (stmt->defaultBody) {
        compileBlock(stmt->defaultBody.get());
    }

    for (auto offset : endJumps) {
        chunk().patchJump(offset);
    }
    current->isUnreachable = false;
}


// 중단/계속은 블록 끝을 거치지 않고 빠져나가므로, 루프 안에서 연 핸들러와 지역 변수를 먼저 정리한다.
void Compiler::emitLeaveToLoop(const LoopContext& loop) {
    for (int i = loop.tryDepth; i < current->tryDepth; i++) {
        chunk().emitOp(OpCode::OP_TRY_END, 0);
    }
    emitDiscardLocals(loop.localCount, 0);
}


void Compiler::compileTryCatch(TryCatchStatement* stmt) {
    size_t tryBeginOffset = chunk().emitJump(OpCode::OP_TRY_BEGIN, 0);

    beginScope();
    current->tryDepth++;
    compileStatements(stmt->tryBody->statements);
    current->tryDepth--;
    endScope(0);
    // 시도 블록이 리턴/중단/계속으로 끝나도 실패 블록은 예외 경로로 도달하므로 컴파일해야 한다.
    current->isUnreachable = false;

    chunk().emitOp(OpCode::OP_TRY_END, 0);
    size_t skipCatch = chunk().emitJump(OpCode::OP_JUMP, 0);

    chunk().patchJump(tryBeginOffset);

    // catch 블록: 에러가 스택에 있음
    beginScope();
    declareLocal(stmt->errorName);
    compileStatements(stmt->catchBody->statements);
    endScope(0);

    chunk().patchJump(skipCatch);
    current->isUnreachable = false;
}


void Compiler::compileImport(ImportStatement* stmt) {
    uint16_t nameIdx = chunk().addConstant(make_shared<String>(stmt->filename));
    chunk().emitOpAndUint16(OpCode::OP_IMPORT, nameIdx, 0);
    chunk().emitOp(OpCode::OP_POP, 0); // 가져온 파일의 마지막 값
}


void Compiler::compileYield(YieldStatement* stmt) {
    if (!chunk().hasYield) {
        throw RuntimeException(kYieldOutsideMessage, stmt->line);
    }
    compileExpression(stmt->expression.get());
    chunk().emitOp(OpCode::OP_YIELD, 0);
}

