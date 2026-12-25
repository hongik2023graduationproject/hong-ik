#ifndef TYPE_CHECKER_H
#define TYPE_CHECKER_H

#include "analysis/type.h"
#include "syntax/ast/program.h"
#include "syntax/token.h"
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

// Phase A 정적 타입 검사기 (spec 2.1).
// 파서 결과(AST)에 대해 동작하는 별도 패스 — evaluator/VM/런타임 동작 변경 없음.

enum class Severity {
    WARNING,
    ERROR,
};

// CLI `--type-check=` 모드 (spec D4)
enum class TypeCheckMode {
    Off,
    Warn,    // 진단 출력 후 실행 계속 (Phase A 기본값)
    Strict,  // 파일 모드에서 진단 발생 시 실행 중단. REPL에서는 Warn으로 강등.
};

// 진단 위치·코드 (spec D5)
struct TypeDiagnostic {
    long long line;
    long long column;     // 가능하면, 없으면 0
    Severity severity;
    std::string code;     // "TC001"~ (spec D8)
    std::string message;  // 한글 메시지
};

class TypeChecker {
public:
    struct Result {
        std::vector<TypeDiagnostic> diagnostics;
        bool hasErrors() const;
    };

    // REPL은 식의 값을 바로 보여 주므로, 결과를 버린 문장을 경고하지 않는다.
    enum class Input { File, Repl };

    explicit TypeChecker(Input input = Input::File); // 빌트인 시그니처 prepopulate (spec D2.1)

    // 한 Program AST를 검사. 글로벌/클래스 스코프는 누적 보존됨 (REPL 다중 호출 대응).
    Result check(const std::shared_ptr<Program>& program);

private:
    using TypesByName = std::map<std::string, std::shared_ptr<Type>>;

    struct Scope {
        TypesByName vars;
        TypesByName narrowed; // 이 블록에서 '없음'이 아님을 확인한 이름 (spec D3)
    };
    std::vector<Scope> scopes_;                                      // 함수/블록 스코프 push/pop
    size_t flowDepth_ = 0; // 지금 검사 중인 함수, 반복문, 시도 본문의 스코프 깊이. 맨 바깥은 0
    TypesByName globalTypes_;                                        // 누적 보존
    TypesByName globalNarrowed_;                                     // check마다 비운다
    std::map<std::string, std::shared_ptr<ClassType>> classTypes_;   // 누적 보존

    // Phase B-2: 클래스 본문 정보 (spec D5). 필드/메서드는 자신 것만 — 부모는 lookup 시 체인 탐색.
    struct ClassInfo {
        std::string name;
        std::string parentName;
        int constructorArity = 0;
        std::map<std::string, std::shared_ptr<Type>> fields;
        std::map<std::string, std::shared_ptr<FunctionType>> methods;
    };
    std::map<std::string, ClassInfo> classInfos_;
    std::string currentClassName_;  // 클래스 본문 검사 중인 클래스 (자기.필드 대입용)
    std::vector<TypeDiagnostic> diagnostics_;
    std::shared_ptr<Type> currentReturnType_;
    std::string currentFunctionName_;  // TC103 진단 메시지용
    bool hasImports_       = false;
    int functionDepth_     = 0;
    int tryDepth_          = 0;
    Input input_;
    const Statement* shownStatement_ = nullptr; // 파일의 마지막 식. 실행기가 값을 보여 준다.
    std::vector<std::shared_ptr<Type>> unpackedTypes_; // 지금 여러 자리에 나눠 담는 값들의 타입
    std::vector<std::set<std::string>> namesInBlocks_; // 지금 검사 중인 블록들에서 선언하는 이름
    long long currentLine_ = 0;  // 토큰 보유 노드 방문 시 갱신 (evaluator current_line 준용)

    void checkStatement(const std::shared_ptr<Statement>& stmt);
    void checkStatements(const std::vector<std::shared_ptr<Statement>>& statements);
    bool isDeclaredLater(const std::string& name) const;
    void checkDiscardedValue(const std::shared_ptr<Expression>& expression); // type_checker_discard.cpp
    bool assignsFieldNameToItself(const AssignmentStatement& assign) const; // 생성자의 이름 = 이름
    // 지금 이 이름으로 부르면 내장 함수인가? 아래쪽이나 가져온 파일에서 다시 정의했을 수 있으면 아니다.
    bool isSurelyBuiltin(const std::string& name);
    std::shared_ptr<Type> typeWithoutDiagnostics(const std::shared_ptr<Expression>& expression);
    void checkMemberAssignment(MemberAssignmentStatement& assign);
    void checkFunctionStatement(FunctionStatement& fn);
    // declareName=false: 클래스 메서드 — 이름을 스코프에 올리지 않는다 (직접 호출은 양 런타임 거부, 부록 C)
    void checkFunctionLike(FunctionStatement& fn, bool declareName);
    void checkClassStatement(ClassStatement& cls);  // type_checker_class.cpp
    void checkClassBody(ClassStatement& cls);
    std::shared_ptr<Type> inferExpression(const std::shared_ptr<Expression>& expr);
    std::shared_ptr<Type> inferCallExpression(CallExpression& call);
    std::shared_ptr<Type> inferPossessive(PossessiveExpression& possessive);
    std::shared_ptr<Type> inferCallResult(const std::string& calleeName, const std::shared_ptr<Type>& calleeType,
        const std::vector<std::shared_ptr<Type>>& argTypes);
    std::shared_ptr<Type> inferInfixExpression(InfixExpression& infix);
    // 조건이 참(holds) 또는 거짓일 때 '없음'이 아닌 이름과 그 타입
    TypesByName narrowingsWhen(const std::shared_ptr<Expression>& condition, bool holds);
    // '경우 정수:'나 '경우 고양이:'가 맞았을 때 비교하는 이름의 타입
    TypesByName narrowingsInCase(const Expression* subject, const Expression* caseValue);
    // 새 스코프에서 본문을 검사하고, 끝까지 남은 좁힘을 돌려준다.
    TypesByName checkBranch(TypesByName narrowed, const std::shared_ptr<BlockStatement>& body);
    // 함수, 반복문, 시도의 본문. 여기서 빠져나가도 바깥 문장은 이어서 실행될 수 있다.
    void checkFlowBody(const std::shared_ptr<BlockStatement>& body);
    bool alwaysLeaves(const Statement* statement);

    // Phase B-2 클래스 헬퍼 (spec D5)
    const ClassInfo* findClassInfo(const std::string& className) const;
    std::vector<std::string> ancestorChainOf(const std::string& className) const;
    std::shared_ptr<Type> instanceTypeOf(const std::string& className) const;
    std::shared_ptr<Type> lookupField(const std::string& className, const std::string& field) const;
    std::shared_ptr<FunctionType> lookupMethod(const std::string& className,
                                               const std::string& method) const;

    void pushScope();
    void popScope();
    void declare(const std::string& name, std::shared_ptr<Type> type);
    std::shared_ptr<Type> lookup(const std::string& name);
    TypesByName& narrowingsAt(size_t depth); // 0은 맨 바깥
    TypesByName& currentNarrowings();
    void forgetNarrowing(const std::string& name);

    void error(long long line, const std::string& code, const std::string& msg);
    void warn(long long line, const std::string& code, const std::string& msg);
    void warnWrongInitialValue(const Type& declared, const std::string& name, const Type& value);
    void warnUnknownName(const std::string& name); // TC006
    void warnUnresolvedOptional(const OptionalType& opt);  // TC501 공통 발화
    void warnBinaryIncompatible(const std::string& opText, const Type& left, const Type& right);  // TC601
    void warnUnknownMember(const std::string& className, const std::string& member);  // TC201
    // 사용자 함수/메서드 공용 인자 검사 (TC101/TC102)
    void checkCallArguments(const FunctionType& func, const std::string& calleeName,
                            const std::vector<std::shared_ptr<Type>>& argTypes);

    // 타입 표기 토큰 → Type. 기본 키워드는 PrimType, IDENTIFIER는 classTypes_ lookup
    // (미등록 클래스 이름은 AnyType — Task 10에서 진단 처리).
    std::shared_ptr<Type> typeFromToken(const std::shared_ptr<Token>& tok, bool optional);

    void registerBuiltins();
};

#endif // TYPE_CHECKER_H
