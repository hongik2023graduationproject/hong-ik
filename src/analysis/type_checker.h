#ifndef TYPE_CHECKER_H
#define TYPE_CHECKER_H

#include "analysis/type.h"
#include "syntax/ast/program.h"
#include "syntax/token.h"
#include <functional>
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

    // 선언보다 좁게 아는 타입 (spec D3)
    struct Narrowed {
        std::shared_ptr<Type> type;
        bool byValue = false; // 확인한 것이 아니라 담은 값으로 안다. 나중에 실행되는 코드에서는 믿지 않는다.
    };
    // 변수 이름이나 필드 자리(fieldPlace)로 찾는다.
    using Narrowings = std::map<std::string, Narrowed>;
    using Flow       = std::vector<Narrowings>; // 맨 바깥부터 지금 스코프까지의 좁힘

    struct Branch {
        Flow end; // 본문 끝에 남은 좁힘
        bool leaves = false;
    };

    struct Scope {
        TypesByName vars;
        Narrowings narrowed;
    };
    std::vector<Scope> scopes_;                                      // 함수/블록 스코프 push/pop
    size_t flowDepth_ = 0; // 지금 검사 중인 함수, 반복문, 시도 본문의 스코프 깊이. 맨 바깥은 0
    TypesByName globalTypes_;                                        // 누적 보존
    Narrowings globalNarrowed_;                                      // check마다 비운다
    long long callsSeen_ = 0; // 사용자 코드를 돌릴 수 있는 호출을 본 횟수
    std::set<const InfixExpression*> callsOnRight_; // 오른쪽에서 그런 호출을 하는 식. 왼쪽에서 확인한 필드를 믿지 않는다.
    size_t repeatDepth_ = 0; // 지금 검사 중인 반복문이 겹친 수
    size_t functionScope_ = 0; // 지금 검사 중인 함수가 시작한 스코프 깊이. 함수 밖이면 0
    std::set<std::string> emptiedInFunctions_; // 지금까지 본 함수가 '없음'일 수 있는 값을 담은 바깥 변수
    // 앞선 검사에서 찾은 것까지. 함수 본문은 아래에 선언한 함수도 부를 수 있다.
    std::set<std::string> emptiedAnywhere_;
    // '?' 없이 선언했어도 '없음'이 나올 수 있는 멤버: "클래스.이름"
    std::set<std::string> membersMaybeNothing_;
    std::map<std::string, std::shared_ptr<ClassType>> classTypes_;   // 누적 보존

    // Phase B-2: 클래스 본문 정보 (spec D5). 필드/메서드는 자신 것만 — 부모는 lookup 시 체인 탐색.
    struct ClassInfo {
        std::string name;
        std::string parentName;
        int constructorArity = 0;
        std::map<std::string, std::shared_ptr<Type>> fields;
        std::set<std::string> fieldsWithoutDefault;
        std::map<std::string, std::shared_ptr<FunctionType>> methods;
    };
    std::map<std::string, ClassInfo> classInfos_;
    std::set<std::string> functionNames_; // 맨 바깥에 선언한 함수. 아래에서 선언한 것까지
    std::set<std::string> methodNames_;   // 모든 클래스의 메서드. 아래에서 선언한 것까지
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

    void checkProgram(const Program& program);
    void checkStatement(const std::shared_ptr<Statement>& stmt);
    void checkStatements(const std::vector<std::shared_ptr<Statement>>& statements);
    bool isDeclaredLater(const std::string& name) const;
    void collectCallableNames(const Program& program);
    // '앞말의 이름'이 사용자 코드를 돌릴 수 있는가? 앞말의 클래스를 모를 때도 쓴다.
    bool mayCallUserCode(const std::string& name);
    void warnRepeatedName(const std::string& name, long long line, std::map<std::string, long long>& declaredLines);
    void warnRepeatedParameters(const std::vector<std::shared_ptr<IdentifierExpression>>& parameters);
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
    // 이 클래스의 객체에서 '없음'이 나올 수 있는 멤버를 조상의 멤버까지 적는다.
    void noteMembersMaybeNothing(const ClassStatement& cls);
    std::shared_ptr<Type> inferExpression(const std::shared_ptr<Expression>& expr);
    void checkCutInterpolation(const Expression* left, const Expression* right);
    std::shared_ptr<Type> inferCallExpression(CallExpression& call);
    std::shared_ptr<Type> inferPossessive(PossessiveExpression& possessive);
    std::shared_ptr<Type> inferCallResult(const std::string& calleeName, const std::shared_ptr<Type>& calleeType,
        const std::vector<std::shared_ptr<Type>>& argTypes);
    std::shared_ptr<Type> inferInfixExpression(InfixExpression& infix);
    // 조건이 참(holds) 또는 거짓일 때 '없음'이 아닌 이름과 그 타입
    Narrowings narrowingsWhen(const std::shared_ptr<Expression>& condition, bool holds);
    // '경우 정수:'나 '경우 고양이:'가 맞았을 때 비교하는 이름의 타입
    Narrowings narrowingsInCase(const Expression* subject, const Expression* caseValue);
    // 새 스코프에서 가지를 검사하고, 좁힘은 검사하기 전으로 되돌린다.
    Branch checkBranch(Narrowings narrowed, const std::function<void()>& checkBody, const BlockStatement* body);
    Branch checkBranch(Narrowings narrowed, const std::shared_ptr<BlockStatement>& body);
    // 아래 문장에 오는 모든 길에서 아는 것만 남긴다.
    void continueAfter(const std::vector<Branch>& branches);
    // 함수, 반복문, 시도의 본문. 여기서 빠져나가도 바깥 문장은 이어서 실행될 수 있다.
    void checkFlowBody(const std::shared_ptr<BlockStatement>& body);
    // 여러 번 도는 본문. 본문이 비우는 변수는 처음부터 비어 있을 수 있다고 보고 다시 검사한다.
    void checkRepeated(const std::function<void()>& checkBody);
    // 나중에 실행되는 본문. 바깥 변수에 지금 담긴 값은 그때 달라질 수 있다.
    void checkFunctionScope(const std::function<void()>& checkBody);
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
    size_t declaredDepth(const std::string& name) const; // 0은 맨 바깥
    std::shared_ptr<Type> declaredType(const std::string& name) const;
    Narrowings& narrowingsAt(size_t depth);
    Narrowings& currentNarrowings();
    const Narrowed* findNarrowed(const Flow& flow, const std::string& name) const;
    Flow currentFlow();
    void restoreFlow(Flow flow);
    Flow join(const Flow& left, const Flow& right) const;
    static Narrowings join(const Narrowings& left, const Narrowings& right);
    static bool mayBeNothing(const Type& type);
    bool mayBeNothing(const Expression& value, const Type& type);
    bool memberMayBeNothing(const std::string& className, const std::string& member) const;
    // 변수에 담은 값에 맞춰 좁힘을 고친다.
    void narrowByValue(const std::string& name, const Expression& value, const Type& type);
    // '지금.다음', '지금의 다음'처럼 이름에 붙은 필드의 자리. 다른 식이면 빈 문자열
    std::string fieldPlace(const Expression* expression);
    void forgetFieldsNamed(const std::string& field);
    // 부른 함수가 비울 수 있는 변수와 필드는 더 믿지 않는다.
    void forgetValuesAfterCall();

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
