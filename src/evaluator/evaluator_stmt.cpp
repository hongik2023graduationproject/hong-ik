#include "common/josa.h"
#include "common/utf8.h"
#include "evaluator/evaluator.h"
#include "runtime/case_bound.h"
#include "runtime/checked_int.h"
#include "runtime/environment.h"
#include "runtime/equality.h"
#include "runtime/error_message.h"
#include "runtime/runtime_exception.h"
#include "runtime/type_match.h"
#include "syntax/ast/expressions.h"
#include "syntax/ast/literals.h"
#include <fstream>
#include <memory>

using namespace std;

shared_ptr<Object> Evaluator::evalStatement(Statement* statement, Environment* environment) {
    if (auto* import_statement = dynamic_cast<ImportStatement*>(statement)) {
        return evalImport(import_statement->filename, environment);
    }
    if (auto* expression_statement = dynamic_cast<ExpressionStatement*>(statement)) {
        return eval(expression_statement->expression.get(), environment);
    }
    if (auto* initialization_statement = dynamic_cast<InitializationStatement*>(statement)) {
        return evalInitializationStatement(initialization_statement, environment);
    }
    if (auto* assignment_statement = dynamic_cast<AssignmentStatement*>(statement)) {
        return evalAssignmentStatement(assignment_statement, environment);
    }
    if (auto* member_assign = dynamic_cast<MemberAssignmentStatement*>(statement)) {
        return evalMemberAssignmentStatement(member_assign, environment);
    }
    if (auto* idx_assign = dynamic_cast<IndexAssignmentStatement*>(statement)) {
        return evalIndexAssignmentStatement(idx_assign, environment);
    }
    if (auto* compound_statement = dynamic_cast<CompoundAssignmentStatement*>(statement)) {
        return evalCompoundAssignmentStatement(compound_statement, environment);
    }
    if (auto* unpack = dynamic_cast<UnpackStatement*>(statement)) {
        return evalUnpackStatement(unpack, environment);
    }
    if (auto* block_statement = dynamic_cast<BlockStatement*>(statement)) {
        return evalBlockStatement(block_statement->statements, environment);
    }
    if (auto* if_statement = dynamic_cast<IfStatement*>(statement)) {
        return evalIfStatement(if_statement, environment);
    }
    if (auto* while_statement = dynamic_cast<WhileStatement*>(statement)) {
        return evalWhileStatement(while_statement, environment);
    }
    if (auto* foreach_statement = dynamic_cast<ForEachStatement*>(statement)) {
        return evalForEachStatement(foreach_statement, environment);
    }
    if (auto* for_range = dynamic_cast<ForRangeStatement*>(statement)) {
        return evalForRangeStatement(for_range, environment);
    }
    if (auto* trycatch = dynamic_cast<TryCatchStatement*>(statement)) {
        return evalTryCatchStatement(trycatch, environment);
    }
    if (dynamic_cast<BreakStatement*>(statement)) {
        return make_shared<BreakSignal>();
    }
    if (dynamic_cast<ContinueStatement*>(statement)) {
        return make_shared<ContinueSignal>();
    }
    if (auto* return_statement = dynamic_cast<ReturnStatement*>(statement)) {
        return evalReturnStatement(return_statement, environment);
    }
    if (auto* yield = dynamic_cast<YieldStatement*>(statement)) {
        if (!activeGenerator) {
            throw RuntimeException(kYieldOutsideMessage, current_line);
        }
        activeGenerator->elements.push_back(eval(yield->expression.get(), environment));
        return nullptr;
    }
    if (auto* function_statement = dynamic_cast<FunctionStatement*>(statement)) {
        return evalFunctionStatement(function_statement, environment);
    }
    if (auto* match_statement = dynamic_cast<MatchStatement*>(statement)) {
        return evalMatchStatement(match_statement, environment);
    }
    if (auto* class_statement = dynamic_cast<ClassStatement*>(statement)) {
        return evalClassStatement(class_statement, environment);
    }
    throw RuntimeException(statement->String() + " 알 수 없는 구문입니다.", current_line);
}

shared_ptr<Object> Evaluator::evalInitializationStatement(InitializationStatement* initialization_statement, Environment* environment) {
    current_line = initialization_statement->type ? initialization_statement->type->line : current_line;
    const string& name = initialization_statement->name;
    if (environment->store.contains(name)) {
        throw RuntimeException(assignment_error::kRedeclared + name, current_line);
    }
    auto value = eval(initialization_statement->value.get(), environment);
    checkDeclaredType(*value, initialization_statement->type->text, initialization_statement->isOptional, name,
        valueSourceOf(initialization_statement->value.get()));
    environment->Declare(name, value, initialization_statement->type->text, initialization_statement->isOptional);
    return value;
}

void Evaluator::checkDeclaredType(
    const Object& value, const string& typeName, bool optional, const string& name, ValueSource source) const {
    if (value.type == ObjectType::NULL_OBJ) {
        if (!optional) {
            throw RuntimeException(assignment_error::kNull, current_line);
        }
        return;
    }
    if (!typeName.empty() && !matchesTypeName(value, typeName)) {
        throw RuntimeException(typeMismatchMessage(name, typeName, value.type, source), current_line);
    }
}

shared_ptr<Object> Evaluator::evalAssignmentStatement(AssignmentStatement* assignment_statement, Environment* environment) {
    auto value = eval(assignment_statement->value.get(), environment);
    return assignVariable(
        assignment_statement->name, value, valueSourceOf(assignment_statement->value.get()), environment);
}

shared_ptr<Object> Evaluator::assignVariable(
    const string& name, shared_ptr<Object> value, ValueSource source, Environment* environment) {
    auto* owner = environment->Owner(name);
    if (!owner) {
        throw RuntimeException(
            undeclaredAssignmentMessage(name, value->type, variableNames(environment)), current_line);
    }
    if (auto declared = owner->declarations.find(name); declared != owner->declarations.end()) {
        checkDeclaredType(*value, declared->second.typeName, declared->second.optional, name, source);
    }
    owner->store[name] = value;
    return value;
}

shared_ptr<Object> Evaluator::evalMemberAssignmentStatement(
    MemberAssignmentStatement* statement, Environment* environment) {
    auto target         = eval(statement->object.get(), environment);
    const string& field = statement->member;
    // 새 필드는 클래스 안에서 '자기'로만 만들 수 있다. 복합 대입은 어디서든 있는 필드여야 한다.
    auto* identifier          = dynamic_cast<IdentifierExpression*>(statement->object.get());
    const bool mayCreateField = identifier && identifier->name == "자기" && !statement->op;
    auto before               = mayCreateField ? nullptr : evalMemberAccess(target, field);
    auto* instance            = dynamic_cast<Instance*>(target.get());
    if (!instance) {
        throw RuntimeException("멤버 설정은 인스턴스에서만 사용할 수 있습니다.", current_line);
    }

    auto value = eval(statement->value.get(), environment);
    if (statement->op) {
        value = applyCompoundOperator(*statement->op, before, value);
    }
    const auto& declared = instance->classDef->declaredFields;
    if (auto type = declared.find(field); type != declared.end()) {
        checkDeclaredType(*value, type->second.typeName, type->second.optional, field,
            statement->op ? ValueSource::Plain : valueSourceOf(statement->value.get()));
    }
    instance->fields->Set(field, value);
    return value;
}

shared_ptr<Object> Evaluator::applyCompoundOperator(
    const Token& op, const shared_ptr<Object>& before, const shared_ptr<Object>& value) {
    Token arithmetic = op;
    arithmetic.type  = compoundToArithmeticOp(op.type);
    arithmetic.text.pop_back(); // "+=" → "+"
    return evalInfixExpression(&arithmetic, before, value);
}

shared_ptr<Object> Evaluator::evalIndexAssignmentStatement(IndexAssignmentStatement* idx_assign, Environment* environment) {
    auto collection = eval(idx_assign->collection.get(), environment);
    auto index      = eval(idx_assign->index.get(), environment);
    auto before     = idx_assign->op ? evalIndexExpression(collection, index) : nullptr;
    auto value      = eval(idx_assign->value.get(), environment);
    if (idx_assign->op) {
        value = applyCompoundOperator(*idx_assign->op, before, value);
    }

    if (auto* arr = dynamic_cast<Array*>(collection.get())) {
        auto* idx = dynamic_cast<Integer*>(index.get());
        if (!idx) throw RuntimeException(indexTypeMessage("배열"), current_line);
        long long actualIdx = idx->value;
        if (actualIdx < 0) actualIdx += static_cast<long long>(arr->elements.size());
        if (actualIdx < 0 || actualIdx >= static_cast<long long>(arr->elements.size()))
            throw RuntimeException(indexRangeMessage("배열", idx->value, arr->elements.size()), current_line);
        arr->elements[actualIdx] = value;
    } else if (auto* hm = dynamic_cast<HashMap*>(collection.get())) {
        auto* key = dynamic_cast<String*>(index.get());
        if (!key) throw RuntimeException(kDictionaryKeyMessage, current_line);
        hm->pairs[key->value] = value;
    } else {
        throw RuntimeException("인덱스 대입이 지원되지 않는 형식입니다.", current_line);
    }
    return value;

}

shared_ptr<Object> Evaluator::evalCompoundAssignmentStatement(CompoundAssignmentStatement* compound_statement, Environment* environment) {
    current_line = compound_statement->op ? compound_statement->op->line : current_line;
    auto before = environment->Get(compound_statement->name);
    if (before == nullptr) {
        throw RuntimeException(unknownNameMessage(compound_statement->name, knownNames(environment)), current_line);
    }

    auto rhs = eval(compound_statement->value.get(), environment);

    auto result = applyCompoundOperator(*compound_statement->op, before, rhs);
    return assignVariable(compound_statement->name, result, ValueSource::Plain, environment);
}

shared_ptr<Object> Evaluator::evalUnpackStatement(UnpackStatement* unpack, Environment* environment) {
    const auto value = eval(unpack->value.get(), environment);
    auto* tuple      = dynamic_cast<Tuple*>(value.get());
    auto* array      = dynamic_cast<Array*>(value.get());
    if (!tuple && !array) {
        throw RuntimeException(kNotUnpackableMessage, current_line);
    }
    // 배열의 원소를 그 배열에 도로 담을 수 있으므로 먼저 옮겨 적는다.
    const auto elements = tuple ? tuple->elements : array->elements;
    if (elements.size() != unpack->targets.size()) {
        throw RuntimeException(unpackCountMessage(elements.size(), unpack->targets.size()), current_line);
    }

    struct Unpacking {
        const vector<shared_ptr<Object>>*& active;
        const vector<shared_ptr<Object>>* outer;
        ~Unpacking() {
            active = outer;
        }
    } unpacking{unpackedElements, unpackedElements};
    unpackedElements = &elements;
    for (const auto& target : unpack->targets) {
        eval(target.get(), environment);
    }
    return nullptr;
}

shared_ptr<Object> Evaluator::evalIfStatement(IfStatement* if_statement, Environment* environment) {
    auto condition = eval(if_statement->condition.get(), environment);

    auto* boolean = dynamic_cast<Boolean*>(condition.get());
    if (!boolean) {
        throw RuntimeException(kConditionMessage, current_line);
    }
    // 블록 스코프 (런타임 일관성 D2 — VM 시맨틱 합치): 분기 내 선언은 밖에서 안 보임
    if (boolean->value) {
        auto blockEnv = make_shared<Environment>(environment->shared_from_this());
        return eval(if_statement->consequence.get(), blockEnv.get());
    } else if (if_statement->then != nullptr) {
        auto blockEnv = make_shared<Environment>(environment->shared_from_this());
        return eval(if_statement->then.get(), blockEnv.get());
    }
    return nullptr;

}

shared_ptr<Object> Evaluator::evalWhileStatement(WhileStatement* while_statement, Environment* environment) {
    shared_ptr<Object> result = nullptr;
    while (true) {
        if (limiter) limiter->incrementLoopCounter();

        auto condition = eval(while_statement->condition.get(), environment);
        auto* boolean = dynamic_cast<Boolean*>(condition.get());
        if (!boolean) {
            throw RuntimeException(kConditionMessage, current_line);
        }
        if (!boolean->value) break;

        auto loopEnv = make_shared<Environment>(environment->shared_from_this());
        result = eval(while_statement->body.get(), loopEnv.get());

        if (dynamic_cast<ContinueSignal*>(result.get())) continue;
        if (dynamic_cast<BreakSignal*>(result.get())) return nullptr;
        if (dynamic_cast<ReturnValue*>(result.get())) return result;
    }
    return nullptr;
}

shared_ptr<Object> Evaluator::evalForEachStatement(ForEachStatement* foreach_statement, Environment* environment) {
    auto iterable = eval(foreach_statement->iterable.get(), environment);
    shared_ptr<Object> result = nullptr;

    if (auto* map = dynamic_cast<HashMap*>(iterable.get())) {
        auto keys = make_shared<Array>();
        for (const auto& [key, value] : map->pairs) {
            keys->elements.push_back(make_shared<String>(key));
        }
        iterable = keys;
    }
    auto* array = dynamic_cast<Array*>(iterable.get());
    auto* tuple = dynamic_cast<Tuple*>(iterable.get());
    if (array || tuple) {
        const auto& elements = array ? array->elements : tuple->elements;
        for (size_t i = 0; i < elements.size(); i++) {
            auto element = elements[i]; // 본문이 배열을 바꿔도 안전하도록 색인으로 돈다
            if (limiter) limiter->incrementLoopCounter();
            checkDeclaredType(*element, foreach_statement->elementType->text, foreach_statement->elementOptional,
                foreach_statement->elementName, ValueSource::Iteration);
            auto loopEnv = make_shared<Environment>(environment->shared_from_this());
            loopEnv->Declare(foreach_statement->elementName, element, foreach_statement->elementType->text,
                foreach_statement->elementOptional);
            result = eval(foreach_statement->body.get(), loopEnv.get());
            if (dynamic_cast<ContinueSignal*>(result.get())) continue;
            if (dynamic_cast<BreakSignal*>(result.get())) return nullptr;
            if (dynamic_cast<ReturnValue*>(result.get())) return result;
        }
    } else if (auto* str = dynamic_cast<String*>(iterable.get())) {
        auto codePoints = utf8::toCodePoints(str->value);
        for (size_t i = 0; i < codePoints.size(); i++) {
            if (limiter) limiter->incrementLoopCounter();
            auto ch = make_shared<String>(codePoints[i]);
            checkDeclaredType(*ch, foreach_statement->elementType->text, foreach_statement->elementOptional,
                foreach_statement->elementName, ValueSource::Iteration);
            auto loopEnv = make_shared<Environment>(environment->shared_from_this());
            loopEnv->Declare(foreach_statement->elementName, ch, foreach_statement->elementType->text,
                foreach_statement->elementOptional);
            result = eval(foreach_statement->body.get(), loopEnv.get());
            if (dynamic_cast<ContinueSignal*>(result.get())) continue;
            if (dynamic_cast<BreakSignal*>(result.get())) return nullptr;
            if (dynamic_cast<ReturnValue*>(result.get())) return result;
        }
    } else {
        throw RuntimeException(kNotIterableMessage, current_line);
    }
    return nullptr;
}

static long long checkedStep(long long value, long long step, long long line) {
    auto next = checked_int::add(value, step);
    if (!next) {
        throw RuntimeException(checked_int::kOverflowMessage, line);
    }
    return *next;
}

long long Evaluator::evalRangePart(Expression* expression, RangePart part, Environment* environment) {
    auto value    = eval(expression, environment);
    auto* integer = dynamic_cast<Integer*>(value.get());
    if (!integer) {
        throw RuntimeException(rangePartMessage(part, value->type), current_line);
    }
    return integer->value;
}

shared_ptr<Object> Evaluator::evalForRangeStatement(ForRangeStatement* for_range, Environment* environment) {
    const long long start = evalRangePart(for_range->startExpr.get(), RangePart::Start, environment);
    const long long end   = evalRangePart(for_range->endExpr.get(), RangePart::End, environment);
    long long step        = 1;
    if (for_range->stepExpr) {
        step = evalRangePart(for_range->stepExpr.get(), RangePart::Step, environment);
        if (step == 0) {
            throw RuntimeException(kZeroStepMessage, current_line);
        }
    }
    shared_ptr<Object> result = nullptr;
    const bool includesEnd    = for_range->includesEnd;
    for (long long i = start; (step > 0 ? i < end : i > end) || (includesEnd && i == end);) {
        if (limiter) limiter->incrementLoopCounter();
        auto loopEnv = make_shared<Environment>(environment->shared_from_this());
        loopEnv->Declare(for_range->varName, make_shared<Integer>(i), "정수", false);
        result = eval(for_range->body.get(), loopEnv.get());
        if (dynamic_cast<BreakSignal*>(result.get())) return nullptr;
        if (dynamic_cast<ReturnValue*>(result.get())) return result;
        // 본문에서 반복 변수를 바꾸면 바꾼 값에서 이어 간다 (VM과 같다).
        i = checkedStep(static_cast<Integer&>(*loopEnv->store[for_range->varName]).value, step, current_line);
    }
    return nullptr;
}

shared_ptr<Object> Evaluator::evalTryCatchStatement(TryCatchStatement* trycatch, Environment* environment) {
    string message;
    try {
        // 블록 스코프 (런타임 일관성 D2): 시도 블록 내 선언은 밖에서 안 보임
        auto tryEnv = make_shared<Environment>(environment->shared_from_this());
        return eval(trycatch->tryBody.get(), tryEnv.get());
    } catch (const RuntimeException& e) {
        message = e.caughtMessage();
    } catch (const std::exception& e) {
        message = e.what();
    }
    auto catchEnv = make_shared<Environment>(environment->shared_from_this());
    catchEnv->Set(trycatch->errorName, make_shared<String>(message));
    return eval(trycatch->catchBody.get(), catchEnv.get());
}

shared_ptr<Object> Evaluator::evalReturnStatement(ReturnStatement* return_statement, Environment* environment) {
    auto returnValue  = make_shared<ReturnValue>();
    auto value        = eval(return_statement->expression.get(), environment);
    returnValue->value = value;
    returnValue->line  = return_statement->line;
    return returnValue;

}

shared_ptr<Object> Evaluator::evalFunctionStatement(FunctionStatement* function_statement, Environment* environment) {
    auto function = make_shared<Function>();
    function->name               = function_statement->name;
    function->source             = current_source;
    function->body = function_statement->body;
    function->parameterTypes = function_statement->parameterTypes;
    function->parameters     = function_statement->parameters;
    function->defaultValues  = function_statement->defaultValues;
    function->parameterOptionals = function_statement->parameterOptionals;
    function->env            = captureEnvironment(environment);
    function->returnType     = function_statement->returnType;
    function->returnTypeOptional = function_statement->returnTypeOptional;
    environment->Set(function_statement->name, function);
    return function;

}

shared_ptr<Object> Evaluator::evalMatchStatement(MatchStatement* match_statement, Environment* environment) {
    auto subject = eval(match_statement->subject.get(), environment);

    for (size_t i = 0; i < match_statement->caseValues.size(); i++) {
        bool matched = false;
        auto* caseExpr = match_statement->caseValues[i].get();

        // 범위 패턴: 경우 1~5:
        if (auto* rangePattern = dynamic_cast<RangePatternExpression*>(caseExpr)) {
            auto startVal = eval(rangePattern->start.get(), environment);
            auto endVal = eval(rangePattern->end.get(), environment);
            for (const auto& bound : {startVal, endVal}) {
                if (bound->type != ObjectType::INTEGER && bound->type != ObjectType::FLOAT) {
                    throw RuntimeException(caseRangeMessage(bound->type), rangePattern->line);
                }
            }
            // 정수 범위
            if (subject->type == ObjectType::INTEGER &&
                startVal->type == ObjectType::INTEGER &&
                endVal->type == ObjectType::INTEGER) {
                auto subjectInt = dynamic_cast<Integer*>(subject.get())->value;
                auto startInt = dynamic_cast<Integer*>(startVal.get())->value;
                auto endInt = dynamic_cast<Integer*>(endVal.get())->value;
                matched = (subjectInt >= startInt && subjectInt <= endInt);
            }
            // 실수 범위
            else if (subject->type == ObjectType::FLOAT || subject->type == ObjectType::INTEGER) {
                double subjectNum = subject->type == ObjectType::FLOAT
                    ? dynamic_cast<Float*>(subject.get())->value
                    : static_cast<double>(dynamic_cast<Integer*>(subject.get())->value);
                double startNum = startVal->type == ObjectType::FLOAT
                    ? dynamic_cast<Float*>(startVal.get())->value
                    : static_cast<double>(dynamic_cast<Integer*>(startVal.get())->value);
                double endNum = endVal->type == ObjectType::FLOAT
                    ? dynamic_cast<Float*>(endVal.get())->value
                    : static_cast<double>(dynamic_cast<Integer*>(endVal.get())->value);
                matched = (subjectNum >= startNum && subjectNum <= endNum);
            }
        }
        // 경계 패턴: 경우 5 이상:
        else if (auto* boundPattern = dynamic_cast<BoundPatternExpression*>(caseExpr)) {
            const auto limit    = eval(boundPattern->value.get(), environment);
            const auto isNumber = [](const Object& value) {
                return value.type == ObjectType::INTEGER || value.type == ObjectType::FLOAT;
            };
            const auto number = [](const Object& value) {
                return value.type == ObjectType::FLOAT ? static_cast<const Float&>(value).value
                                                       : static_cast<double>(static_cast<const Integer&>(value).value);
            };
            if (!isNumber(*limit)) {
                throw RuntimeException(caseRangeMessage(limit->type), boundPattern->line);
            }
            const auto bound = caseBoundOf(boundPattern->op);
            if (subject->type == ObjectType::INTEGER && limit->type == ObjectType::INTEGER) {
                matched = withinBound(
                    bound, static_cast<const Integer&>(*subject).value, static_cast<const Integer&>(*limit).value);
            } else {
                matched = isNumber(*subject) && withinBound(bound, number(*subject), number(*limit));
            }
        }
        // 타입 패턴: 경우 정수:, 경우 문자: 등
        else if (auto* typePattern = dynamic_cast<TypePatternExpression*>(caseExpr)) {
            auto tokenType = typePattern->typeToken->type;
            if (tokenType == TokenType::정수) matched = (subject->type == ObjectType::INTEGER);
            else if (tokenType == TokenType::실수) matched = (subject->type == ObjectType::FLOAT);
            else if (tokenType == TokenType::문자) matched = (subject->type == ObjectType::STRING);
            else if (tokenType == TokenType::논리) matched = (subject->type == ObjectType::BOOLEAN);
            else if (tokenType == TokenType::배열) matched = (subject->type == ObjectType::ARRAY);
            else if (tokenType == TokenType::사전) matched = (subject->type == ObjectType::HASH_MAP);
        }
        // 일반 값 매칭
        else {
            auto caseVal = eval(caseExpr, environment);
            matched      = matchesCase(*subject, *caseVal);
        }

        // 조건 가드 확인
        if (matched && i < match_statement->caseGuards.size() && match_statement->caseGuards[i]) {
            auto caseEnv = make_shared<Environment>(environment->shared_from_this());
            auto guardResult = eval(match_statement->caseGuards[i].get(), caseEnv.get());
            auto* passed     = dynamic_cast<Boolean*>(guardResult.get());
            if (!passed) {
                throw RuntimeException(kConditionMessage, current_line);
            }
            matched = passed->value;
        }

        if (matched) {
            auto caseEnv = make_shared<Environment>(environment->shared_from_this());
            return eval(match_statement->caseBodies[i].get(), caseEnv.get());
        }
    }
    if (match_statement->defaultBody) {
        auto defaultEnv = make_shared<Environment>(environment->shared_from_this());
        return eval(match_statement->defaultBody.get(), defaultEnv.get());
    }
    return nullptr;

}

static void inheritConstructor(ClassDef& child, const ClassDef& parent) {
    child.constructorParamTypes     = parent.constructorParamTypes;
    child.constructorParams         = parent.constructorParams;
    child.constructorParamOptionals = parent.constructorParamOptionals;
    child.constructorDefaults       = parent.constructorDefaults;
    child.constructorBody           = parent.constructorBody;
    child.source                    = parent.source;
}

shared_ptr<Object> Evaluator::evalClassStatement(ClassStatement* class_statement, Environment* environment) {
    auto classDef = make_shared<ClassDef>();
    classDef->name = class_statement->name;
    classDef->source = current_source;
    classDef->env = captureEnvironment(environment);

    // 상속 처리
    if (!class_statement->parentName.empty()) {
        auto parentObj = environment->Get(class_statement->parentName);
        if (!parentObj) {
            throw RuntimeException(
                "부모 클래스 " + withJosa("'" + class_statement->parentName + "'", "을", "를") + " 찾을 수 없습니다.",
                current_line);
        }
        auto parentDef = dynamic_pointer_cast<ClassDef>(parentObj);
        if (!parentDef) {
            throw RuntimeException(
                withJosa("'" + class_statement->parentName + "'", "은", "는") + " 클래스가 아닙니다.", current_line);
        }
        classDef->parent = parentDef;

        // 부모 필드 복사
        classDef->fieldTypes = parentDef->fieldTypes;
        classDef->fieldNames = parentDef->fieldNames;
        classDef->declaredFields = parentDef->declaredFields;
        classDef->fieldDefaults  = parentDef->fieldDefaults;
        // 부모 메서드 복사
        classDef->methods = parentDef->methods;
        classDef->methodNames = parentDef->methodNames;
        // 부모 생성자 기본값
        if (parentDef->constructorBody && !class_statement->constructorBody) {
            inheritConstructor(*classDef, *parentDef);
        }
    }

    classDef->declareFields(*class_statement);

    // 자식 필드 추가 (중복 없이)
    for (size_t i = 0; i < class_statement->fieldNames.size(); i++) {
        bool found = false;
        for (size_t j = 0; j < classDef->fieldNames.size(); j++) {
            if (classDef->fieldNames[j] == class_statement->fieldNames[i]) {
                classDef->fieldTypes[j] = class_statement->fieldTypes[i];
                found = true;
                break;
            }
        }
        if (!found) {
            classDef->fieldTypes.push_back(class_statement->fieldTypes[i]);
            classDef->fieldNames.push_back(class_statement->fieldNames[i]);
        }

        const string& name = class_statement->fieldNames[i];
        ClassDef::FieldDefault own{name, class_statement->fieldDefaults[i], class_statement->fieldTypes[i]->line,
            current_source, classDef.get()};
        if (classDef->parent && classDef->parent->declaredFields.contains(name)) {
            // 부모가 그 필드를 적은 자리에서 계산한다. 부모의 기본값이 이 값을 읽을 수 있다.
            *std::ranges::find(classDef->fieldDefaults, name, &ClassDef::FieldDefault::field) = std::move(own);
        } else {
            std::erase_if(classDef->fieldDefaults, [&](const auto& earlier) { return earlier.field == name; });
            classDef->fieldDefaults.push_back(std::move(own));
        }
    }

    // 자식 생성자 오버라이드
    if (class_statement->constructorBody) {
        classDef->constructorParamTypes = class_statement->constructorParamTypes;
        classDef->constructorParams = class_statement->constructorParams;
        classDef->constructorParamOptionals = class_statement->constructorParamOptionals;
        classDef->constructorDefaults       = class_statement->constructorDefaults;
        classDef->constructorBody = class_statement->constructorBody;
        classDef->source                    = current_source;
    }

    // 자식 메서드 추가/오버라이드
    for (auto& methodStmt : class_statement->methods) {
        auto fn = make_shared<Function>();
        fn->name               = methodStmt->name;
        fn->source             = current_source;
        fn->parameterTypes = methodStmt->parameterTypes;
        fn->parameters = methodStmt->parameters;
        fn->defaultValues = methodStmt->defaultValues;
        fn->body = methodStmt->body;
        fn->returnType = methodStmt->returnType;
        fn->returnTypeOptional = methodStmt->returnTypeOptional;
        fn->parameterOptionals = methodStmt->parameterOptionals;
        fn->env = captureEnvironment(environment);

        bool overridden = false;
        for (size_t i = 0; i < classDef->methodNames.size(); i++) {
            if (classDef->methodNames[i] == methodStmt->name) {
                classDef->methods[i] = fn;
                overridden = true;
                break;
            }
        }
        if (!overridden) {
            classDef->methods.push_back(fn);
            classDef->methodNames.push_back(methodStmt->name);
        }
    }

    environment->Set(class_statement->name, classDef);
    return classDef;

}

TokenType Evaluator::compoundToArithmeticOp(TokenType compoundOp) {
    switch (compoundOp) {
    case TokenType::PLUS_ASSIGN: return TokenType::PLUS;
    case TokenType::MINUS_ASSIGN: return TokenType::MINUS;
    case TokenType::ASTERISK_ASSIGN: return TokenType::ASTERISK;
    case TokenType::SLASH_ASSIGN: return TokenType::SLASH;
    case TokenType::PERCENT_ASSIGN: return TokenType::PERCENT;
    default: throw RuntimeException("알 수 없는 복합 대입 연산자입니다.", current_line);
    }
}
