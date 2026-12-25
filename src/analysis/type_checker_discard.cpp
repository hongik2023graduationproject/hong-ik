// TypeChecker — 아무 일도 하지 않는 문장을 찾는다: 버린 결과, 이름만 적은 함수, 자신에게 다시 담기.
#include "analysis/type_checker.h"
#include "analysis/type_checker_util.h"
#include "common/josa.h"
#include "runtime/builtin_signatures.h"

using type_checker_util::isPrimKind;

namespace {

    // 점수를 정렬, 정렬(점수), 점수.정렬(), 점수의 정렬
    struct DiscardedCall {
        std::string name;
        std::shared_ptr<Expression> subject; // 첫 인자나 앞말
        bool onSubject = false; // 앞말에 붙여 불렀다. 앞말이 객체면 그 객체의 메서드다.
        std::string prefix; // 다시 적어 보일 때 앞말 앞과 뒤에 오는 글
        std::string suffix;
    };

    DiscardedCall readCall(const Expression& expression) {
        DiscardedCall read;
        if (auto* possessive = dynamic_cast<const PossessiveExpression*>(&expression)) {
            read.name      = possessive->name->name;
            read.subject   = possessive->owner;
            read.onSubject = true;
            read.suffix    = "의 " + read.name;
        } else if (auto* method = dynamic_cast<const MethodCallExpression*>(&expression)) {
            read.name      = method->method;
            read.subject   = method->object;
            read.onSubject = true;
            read.suffix    = "." + read.name + (method->arguments.empty() ? "()" : "(…)");
        } else if (auto* call = dynamic_cast<const CallExpression*>(&expression)) {
            auto* callee = dynamic_cast<const IdentifierExpression*>(call->function.get());
            read.name    = callee ? callee->name : "";
            read.subject = call->arguments.empty() ? nullptr : call->arguments.front();
            if (call->withParticles && call->arguments.size() == 1) {
                const bool hasFinal = josa(read.subject->String(), "을", "를") == "을";
                read.suffix         = (hasFinal ? "을 " : "를 ") + read.name;
            } else {
                read.prefix = read.name + "(";
                read.suffix = call->arguments.size() == 1 ? ")" : ", …)";
            }
        }
        return read;
    }

    // 결과를 다시 담을 수 있는 자리인가? 점수, 자기.점수
    bool isPlace(const Expression* expression) {
        if (auto* member = dynamic_cast<const MemberAccessExpression*>(expression)) {
            return isPlace(member->object.get());
        }
        return dynamic_cast<const IdentifierExpression*>(expression) != nullptr;
    }

    bool takesDotCalls(const Type& type) {
        return isPrimKind(type, ObjectType::ARRAY) || isPrimKind(type, ObjectType::STRING)
            || isPrimKind(type, ObjectType::HASH_MAP) || isPrimKind(type, ObjectType::TUPLE);
    }

    std::string nounFor(const Type& type) {
        return isPrimKind(type, ObjectType::ARRAY)  ? "새 배열을"
             : isPrimKind(type, ObjectType::STRING) ? "새 문자를"
                                                    : "새 값을";
    }

} // namespace

bool TypeChecker::isSurelyBuiltin(const std::string& name) {
    return !hasImports_ && !isDeclaredLater(name) && dynamic_cast<BuiltinFunctionType*>(lookup(name).get());
}

std::shared_ptr<Type> TypeChecker::typeWithoutDiagnostics(const std::shared_ptr<Expression>& expression) {
    const auto known = diagnostics_.size();
    auto type        = inferExpression(expression);
    diagnostics_.resize(known);
    return type;
}

void TypeChecker::checkDiscardedValue(const std::shared_ptr<Expression>& expression) {
    const long long line = currentLine_;
    if (auto* identifier = dynamic_cast<IdentifierExpression*>(expression.get())) {
        const std::string& name = identifier->name;
        auto type               = lookup(name);
        auto* function          = dynamic_cast<FunctionType*>(type.get());
        if (!function && !isSurelyBuiltin(name)) {
            return;
        }
        const bool needsArguments = function ? !function->params.empty() && !function->paramHasDefault.front()
                                             : static_cast<BuiltinFunctionType&>(*type).minArity > 0;
        warn(line, "TC702",
            "함수 이름만 적으면 아무 일도 하지 않습니다. 부르려면 '" + name + (needsArguments ? "(…)" : "()")
                + "'처럼 적으세요.");
        return;
    }

    const auto call       = readCall(*expression);
    const auto* signature = findBuiltinSignature(call.name);
    const bool isPure =
        signature && (signature->use == BuiltinUse::Transforms || signature->use == BuiltinUse::Computes);
    // 시도 안에서는 값이 맞는지 보려고 부르기도 한다: 시도: 정수변환(글)
    if (!isPure || tryDepth_ > 0 || !isSurelyBuiltin(call.name)) {
        return;
    }
    auto subjectType = typeWithoutDiagnostics(call.subject);
    if (call.onSubject && !dynamic_cast<PrimType*>(subjectType.get())) {
        return;
    }
    if (dynamic_cast<MethodCallExpression*>(expression.get()) && !takesDotCalls(*subjectType)) {
        return;
    }
    if (signature->use == BuiltinUse::Computes) {
        warn(line, "TC701", withJosa(call.name, "은", "는") + " 값을 돌려줄 뿐입니다. 변수에 담거나 출력하세요.");
        return;
    }
    const std::string returned = withJosa(call.name, "은", "는") + " "
                               + nounFor(signature->retIsAny ? *subjectType : *makePrim(signature->retKind))
                               + " 돌려줍니다. ";
    if (!isPlace(call.subject.get())) {
        warn(line, "TC701", returned + "변수에 담거나 출력하세요.");
        return;
    }
    const std::string place = call.subject->String();
    warn(line, "TC701", returned + place + " = " + call.prefix + place + call.suffix + " 처럼 담으세요.");
}

bool TypeChecker::assignsFieldNameToItself(const AssignmentStatement& assign) const {
    const Expression* value = assign.value.get();
    if (auto* unpacked = dynamic_cast<const UnpackedElement*>(value)) {
        value = unpacked->written.get();
    }
    auto* identifier = dynamic_cast<const IdentifierExpression*>(value);
    return identifier && identifier->name == assign.name && lookupField(currentClassName_, assign.name);
}
