#ifndef COMPILER_H
#define COMPILER_H

#include "runtime/value_source.h"
#include "syntax/ast/expressions.h"
#include "syntax/ast/literals.h"
#include "syntax/ast/program.h"
#include "syntax/ast/statements.h"
#include "vm/chunk.h"
#include "vm/opcode.h"
#include <memory>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

struct Local {
    std::string name;
    int depth;
    bool isCaptured = false; // 클로저에 캡처되었는지
    std::string typeName; // 선언된 타입 이름('?' 포함). 타입 없이 생긴 변수는 빈 문자열
};

struct UpvalueInfo {
    uint16_t index;  // enclosing 함수의 로컬 슬롯 또는 업밸류 슬롯
    bool isLocal;    // true: enclosing의 로컬, false: enclosing의 업밸류
};

struct LoopContext {
    size_t loopStart;
    size_t continueTarget; // for continue: where to jump (may differ from loopStart for for-range)
    std::vector<size_t> breakJumps;
    std::vector<size_t> continueJumps;
    size_t localCount; // 루프를 돌 때 스택에 남아 있어야 하는 지역 변수 수
    int tryDepth; // 루프 진입 시점의 열린 시도 블록 수 — 중단/계속이 그 사이 핸들러를 정리하는 기준
};

struct CompilerState {
    std::shared_ptr<CompiledFunction> function;
    CompilerState* enclosing = nullptr;
    std::vector<Local> locals;
    std::vector<UpvalueInfo> upvalues;
    int scopeDepth = 0;
    std::vector<LoopContext> loops;
    bool isUnreachable = false;
    bool isConstructor    = false;
    uint16_t unpackedSlot = 0; // 지금 여러 자리에 나눠 담는 튜플이 있는 슬롯
    std::unordered_map<std::string, uint16_t> nameConstants; // 이미 상수로 넣은 이름
    int tryDepth = 0; // 현재 함수 안에서 열려 있는 시도 블록 수
};

class Compiler {
public:
    // source: 가져온 파일의 이름. 오류 문장에 적는다
    explicit Compiler(std::string source = "") : source(std::move(source)) {}
    std::shared_ptr<CompiledFunction> Compile(std::shared_ptr<Program> program);
    const std::unordered_map<std::string, std::string>& declaredGlobalTypes() const {
        return globalTypes;
    }

private:
    std::string source;
    CompilerState* current = nullptr;
    std::shared_ptr<CompiledClassDef> currentClass;
    std::unordered_map<std::string, std::string>
        globalTypes; // 최상위 변수의 선언 타입 (함수가 먼저 컴파일돼도 알 수 있게 미리 모은다)
    std::unordered_set<std::string> declaredGlobals;

    void compileStatement(Statement* stmt);
    void compileStatements(const std::vector<std::shared_ptr<Statement>>& statements);
    void compileExpression(Expression* expr);
    void compileExpressionNode(Expression* expr);

    // Statements
    void compileInitialization(InitializationStatement* stmt);
    void compileUnpack(UnpackStatement* stmt);
    void compileAssignment(AssignmentStatement* stmt);
    void compileCompoundAssignment(CompoundAssignmentStatement* stmt);
    void compileBlock(BlockStatement* stmt);
    void compileIf(IfStatement* stmt);
    void compileWhile(WhileStatement* stmt);
    void compileForEach(ForEachStatement* stmt);
    void compileForRange(ForRangeStatement* stmt);
    void compileReturn(ReturnStatement* stmt);
    void compileFunction(FunctionStatement* stmt);
    void compileClass(ClassStatement* stmt);
    void compileMatch(MatchStatement* stmt);
    void compileTryCatch(TryCatchStatement* stmt);
    void emitLeaveToLoop(const LoopContext& loop);
    void compileImport(ImportStatement* stmt);
    void compileMemberAssignment(MemberAssignmentStatement* stmt);
    void compileIndexAssignment(IndexAssignmentStatement* stmt);
    void emitCompoundOperator(const Token& op);
    void compileYield(YieldStatement* stmt);

    // 함수·메서드·람다가 함께 쓰는 단계
    CompilerState beginFunction(const std::string& name, CompilerState* enclosing);
    void declareParameters(const std::vector<std::shared_ptr<IdentifierExpression>>& parameters,
        const std::vector<std::shared_ptr<Token>>& types, const std::vector<bool>& optionals);
    void compileDefaultValues(const std::vector<std::shared_ptr<Expression>>& defaults);
    static std::shared_ptr<Object> literalValue(Expression* expr);
    void setReturnType(const std::shared_ptr<Token>& type, bool optional);
    void compileFunctionBody(FunctionStatement* stmt);
    void emitFunctionValue(const CompilerState& state);
    std::shared_ptr<CompiledFunction> compileFieldDefault(const ClassStatement& stmt, size_t index);
    std::shared_ptr<CompiledFunction> compileConstructor(ClassStatement* stmt);
    std::shared_ptr<CompiledFunction> compileMethod(FunctionStatement* stmt, const std::string& className);

    // Expressions
    void compileInfix(InfixExpression* expr);
    void compilePrefix(PrefixExpression* expr);
    void compileIdentifier(IdentifierExpression* expr);
    void compileIdentifier(const std::string& name, long long line);
    void compileCall(CallExpression* expr);
    void emitCall(OpCode op, uint8_t argCount, const std::string& name, long long line);
    void compileMemberAccess(MemberAccessExpression* expr);
    void compileMethodCall(MethodCallExpression* expr);
    void compilePossessive(PossessiveExpression* expr);
    void compileIndex(IndexExpression* expr);
    void compileSlice(SliceExpression* expr);

    // 변수의 선언과 대입
    void storeVariable(const std::string& name, ValueSource source, long long line);
    void emitDeclCheck(const std::string& typeName, const std::string& name, ValueSource source, long long line);
    void emitRangePartCheck(RangePart part, long long line);
    static std::string declaredTypeName(const std::shared_ptr<Token>& type, bool optional);
    std::string declaredTypeOf(CompilerState* state, const std::string& name);
    void rejectRedeclaration(const std::string& name, long long line);

    // Scope
    void beginScope();
    void endScope(long long line);
    void emitDiscardLocals(size_t keep, long long line);
    bool isDeclaredInScope(const std::string& name) const;
    uint16_t declareLocal(const std::string& name, const std::string& typeName = "");
    int resolveLocal(CompilerState* state, const std::string& name);
    int resolveUpvalue(CompilerState* state, const std::string& name);
    uint16_t addUpvalue(CompilerState* state, uint16_t index, bool isLocal);
    uint16_t identifierConstant(const std::string& name);

    // Optimization
    bool tryConstantFold(InfixExpression* expr);
    void optimize(CompiledFunction& fn);

    // Helpers
    CompiledFunction& chunk();
    void emitConstant(std::shared_ptr<Object> value, long long line);
};

#endif // COMPILER_H
