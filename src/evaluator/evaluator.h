#ifndef EVALUATOR_H
#define EVALUATOR_H

#include "runtime/built_in.h"
#include "runtime/environment.h"
#include "runtime/execution_limiter.h"
#include "runtime/io_interface.h"
#include "runtime/object.h"
#include "runtime/value_source.h"
#include "syntax/ast/literals.h"
#include "syntax/ast/program.h"
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

class Evaluator {
public:
    Evaluator(IOContext* ioCtx = nullptr, ExecutionLimiter* limiter = nullptr);
    ~Evaluator();

    std::shared_ptr<Object> Evaluate(std::shared_ptr<Program> program);

private:
    std::shared_ptr<Environment> environment;
    // 함수·클래스가 잡은 환경 — 소멸자에서 비워 Environment ↔ Function 순환을 끊는다.
    std::vector<std::weak_ptr<Environment>> capturedEnvs;
    size_t capturedEnvsPruneAt = 64;
    std::shared_ptr<Environment> captureEnvironment(Environment* env);
    IOContext* ioCtx = nullptr;
    ExecutionLimiter* limiter = nullptr;

    std::unordered_map<std::string, std::shared_ptr<Builtin>> builtins;

    std::shared_ptr<Object> evalProgram(const std::shared_ptr<Program>& program, Environment* environment);

    std::shared_ptr<Object> eval(Node* node, Environment* environment);

    std::shared_ptr<Object> evalStatement(Statement* statement, Environment* environment);
    std::shared_ptr<Object> evalInitializationStatement(InitializationStatement* initialization_statement, Environment* environment);
    void checkDeclaredType(const Object& value, const std::string& typeName, bool optional, const std::string& name,
        ValueSource source) const;
    long long evalRangePart(Expression* expression, RangePart part, Environment* environment);
    std::shared_ptr<Object> assignVariable(
        const std::string& name, std::shared_ptr<Object> value, ValueSource source, Environment* environment);
    std::shared_ptr<Object> evalAssignmentStatement(AssignmentStatement* assignment_statement, Environment* environment);
    std::shared_ptr<Object> evalMemberAssignmentStatement(
        MemberAssignmentStatement* statement, Environment* environment);
    std::shared_ptr<Object> applyCompoundOperator(
        const Token& op, const std::shared_ptr<Object>& before, const std::shared_ptr<Object>& value);
    std::shared_ptr<Object> evalIndexAssignmentStatement(IndexAssignmentStatement* idx_assign, Environment* environment);
    std::shared_ptr<Object> evalCompoundAssignmentStatement(CompoundAssignmentStatement* compound_statement, Environment* environment);
    std::shared_ptr<Object> evalUnpackStatement(UnpackStatement* unpack, Environment* environment);
    std::shared_ptr<Object> evalIfStatement(IfStatement* if_statement, Environment* environment);
    std::shared_ptr<Object> evalWhileStatement(WhileStatement* while_statement, Environment* environment);
    std::shared_ptr<Object> evalForEachStatement(ForEachStatement* foreach_statement, Environment* environment);
    std::shared_ptr<Object> evalForRangeStatement(ForRangeStatement* for_range, Environment* environment);
    std::shared_ptr<Object> evalTryCatchStatement(TryCatchStatement* trycatch, Environment* environment);
    std::shared_ptr<Object> evalReturnStatement(ReturnStatement* return_statement, Environment* environment);
    std::shared_ptr<Object> evalFunctionStatement(FunctionStatement* function_statement, Environment* environment);
    std::shared_ptr<Object> evalMatchStatement(MatchStatement* match_statement, Environment* environment);
    std::shared_ptr<Object> evalClassStatement(ClassStatement* class_statement, Environment* environment);

    std::shared_ptr<Object> evalExpression(Expression* expression, Environment* environment);
    std::shared_ptr<Object> evalPrefixExpression(PrefixExpression* prefix_expression, Environment* environment);
    std::shared_ptr<Object> evalInfixExpression(InfixExpression* infix_expression, Environment* environment);
    std::shared_ptr<Object> evalIdentifierExpression(IdentifierExpression* identifier_expression, Environment* environment);
    std::shared_ptr<Object> evalCallExpression(CallExpression* call_expression, Environment* environment);
    std::shared_ptr<Object> evalMemberAccessExpression(MemberAccessExpression* member_access, Environment* environment);
    void adviseMethod(const CallExpression& call, Environment* environment);
    std::shared_ptr<Object> evalPossessiveExpression(PossessiveExpression* possessive, Environment* environment);
    std::shared_ptr<Object> evalMethodCallExpression(MethodCallExpression* method_call, Environment* environment);
    std::shared_ptr<Object> evalLambdaExpression(LambdaExpression* lambda_expression, Environment* environment);
    std::shared_ptr<Object> evalPostfixExpression(PostfixExpression* postfix_expression, Environment* environment);
    std::shared_ptr<Object> evalIndexExpression(IndexExpression* index_expression, Environment* environment);
    std::shared_ptr<Object> evalSliceExpression(SliceExpression* slice_expression, Environment* environment);
    std::shared_ptr<Object> evalTupleLiteral(TupleLiteral* tuple_literal, Environment* environment);
    std::shared_ptr<Object> evalArrayLiteral(ArrayLiteral* array_literal, Environment* environment);
    std::shared_ptr<Object> evalHashMapLiteral(HashMapLiteral* hashmap_literal, Environment* environment);

    std::shared_ptr<Object> evalBlockStatement(const std::vector<std::shared_ptr<Statement>>& statements, Environment* environment);

    std::shared_ptr<Object> evalInfixExpression(Token* token, std::shared_ptr<Object> left, std::shared_ptr<Object> right);

    std::shared_ptr<Object> evalIntegerInfixExpression(Token* token, std::shared_ptr<Object> left, std::shared_ptr<Object> right);

    std::shared_ptr<Object> evalFloatInfixExpression(Token* token, std::shared_ptr<Object> left, std::shared_ptr<Object> right);

    std::shared_ptr<Object> evalBooleanInfixExpression(Token* token, std::shared_ptr<Object> left, std::shared_ptr<Object> right);

    std::shared_ptr<Object> evalStringInfixExpression(Token* token, std::shared_ptr<Object> left, std::shared_ptr<Object> right);

    std::shared_ptr<Object> evalPrefixExpression(Token* token, std::shared_ptr<Object> right);

    std::shared_ptr<Object> evalMinusPrefixExpression(std::shared_ptr<Object> right);

    std::shared_ptr<Object> evalBangPrefixExpression(std::shared_ptr<Object> right);

    std::shared_ptr<Object> evalIndexExpression(std::shared_ptr<Object> left, std::shared_ptr<Object> index);

    std::shared_ptr<Object> evalArrayIndexExpression(std::shared_ptr<Object> array, std::shared_ptr<Object> index);

    std::shared_ptr<Object> evalStringIndexExpression(std::shared_ptr<Object> str, std::shared_ptr<Object> index);

    std::shared_ptr<Object> evalHashMapIndexExpression(std::shared_ptr<Object> hashmap, std::shared_ptr<Object> key);

    std::shared_ptr<Object> evalSliceExpression(std::shared_ptr<Object> object, std::shared_ptr<Object> start, std::shared_ptr<Object> end);

    const std::vector<std::shared_ptr<Object>>* unpackedElements = nullptr; // 지금 여러 자리에 나눠 담는 값들
    Array* activeGenerator = nullptr; // 지금 '생산'한 값이 들어갈 곳. 제너레이터 밖에서는 nullptr
    std::shared_ptr<Object> callBuiltin(Builtin& builtin, const std::vector<std::shared_ptr<Object>>& arguments);
    std::shared_ptr<Object> runFunctionBody(Function* fn, Environment* environment);
    std::shared_ptr<Object> applyFunction(std::shared_ptr<Object> function,
        std::vector<std::shared_ptr<Object>> arguments, const std::string& name = "");

    std::shared_ptr<Environment> extendFunctionEnvironment(Function* function, std::vector<std::shared_ptr<Object>> arguments);

    std::shared_ptr<Object> unwrapReturnValue(std::shared_ptr<Object> object);

    bool typeCheck(Token* type, const std::shared_ptr<Object>& value);

    bool typeCheck(ObjectType type, const std::shared_ptr<Object>& value);

    TokenType compoundToArithmeticOp(TokenType compoundOp);

    // 현재 실행 중인 줄 번호 (에러 메시지용)
    long long current_line = 0;
    std::string current_source; // 실행 중인 코드를 가져온 파일. 실행한 파일이면 빈 문자열
    std::shared_ptr<Object> runInSource(const std::string& source, const std::function<std::shared_ptr<Object>()>& run);

    // 재귀 깊이 제한 (무한 재귀 방지)
    int recursionDepth = 0;
    static constexpr int MAX_RECURSION_DEPTH = 1000;

    // 노드에서 줄 번호를 추출

    std::set<std::string> importedFiles;

    std::shared_ptr<Object> evalImport(const std::string& filename, Environment* environment);

    // 문자열 보간 ("글자{식}글자" — 파서가 분해한 InterpolatedStringLiteral)
    std::shared_ptr<Object> evalInterpolatedString(class InterpolatedStringLiteral* node, Environment* environment);

    // 클래스 관련
    std::shared_ptr<Object> instantiateClass(std::shared_ptr<Object> classDefObj, std::vector<std::shared_ptr<Object>> arguments);

    std::shared_ptr<Object> evalMemberAccess(std::shared_ptr<Object> obj, const std::string& member);

    std::shared_ptr<Object> evalMethodCall(std::shared_ptr<Object> obj, const std::string& method,
                                            std::vector<std::shared_ptr<Object>> arguments, Environment* environment);

    [[noreturn]] void throwNoMember(const Object& owner, const std::string& name, bool called) const;

    // 고차 함수
    std::shared_ptr<Object> evalHigherOrderCall(
        const std::string& name, std::vector<std::shared_ptr<Object>> arguments);
    static bool isHigherOrderCall(const std::string& name, size_t argumentCount);
    static void bindParent(
        Environment* environment, const std::shared_ptr<Instance>& self, const ClassDef* definingClass);
    void fillFieldDefaults(const std::shared_ptr<Instance>& instance);
    void runConstructor(const ClassDef& classDef, const std::shared_ptr<Instance>& self,
        std::vector<std::shared_ptr<Object>> arguments);
    static std::vector<std::string> variableNames(const Environment* environment);
    std::vector<std::string> knownNames(const Environment* environment) const;
    void checkArguments(const std::string& callee, const std::string& label,
        const std::vector<std::shared_ptr<Token>>& types,
        const std::vector<std::shared_ptr<IdentifierExpression>>& names, const std::vector<bool>& optionals,
        const std::vector<std::shared_ptr<Expression>>& defaults, Environment* definitionEnv,
        const std::string& source, std::vector<std::shared_ptr<Object>>& arguments);

    // 제너레이터 관련

    // 샌드박스 제한 체크 (시간 초과)
    void checkLimits();
};


#endif // EVALUATOR_H
