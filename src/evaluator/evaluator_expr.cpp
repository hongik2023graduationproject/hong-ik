#include "common/utf8.h"
#include "evaluator/evaluator.h"
#include "runtime/builtin_registry.h"
#include "runtime/checked_int.h"
#include "runtime/environment.h"
#include "runtime/equality.h"
#include "runtime/error_message.h"
#include "runtime/runtime_exception.h"
#include "runtime/slice_utils.h"
#include "runtime/type_names.h"
#include "syntax/ast/expressions.h"
#include "syntax/ast/literals.h"
#include <algorithm>
#include <cmath>
#include <fstream>
#include <memory>

using namespace std;

namespace {
#if defined(_MSC_VER)
#define HONGIK_NOINLINE __declspec(noinline)
#else
#define HONGIK_NOINLINE __attribute__((noinline))
#endif
    // 정수 넘침 검사와 오류 생성은 재귀 경로(eval·중위식 평가) 밖의 함수에서 한다. ASan 빌드는 지역 변수와
    // 임시 객체마다 스택을 따로 잡아서, 이 코드가 eval 프레임에 들어가면 16MB 스택에서 재귀 한도(1000)보다
    // 먼저 스택이 넘친다.
    HONGIK_NOINLINE long long checkedIntegerArithmetic(TokenType op, long long lv, long long rv, long long line) {
        auto result = op == TokenType::PLUS  ? checked_int::add(lv, rv)
                    : op == TokenType::MINUS ? checked_int::sub(lv, rv)
                                             : checked_int::mul(lv, rv);
        if (!result) {
            throw RuntimeException(checked_int::kOverflowMessage, line);
        }
        return *result;
    }

    HONGIK_NOINLINE long long checkedIntegerNegate(long long value, long long line) {
        auto result = checked_int::neg(value);
        if (!result) {
            throw RuntimeException(checked_int::kOverflowMessage, line);
        }
        return *result;
    }

    HONGIK_NOINLINE void checkParticleCall(const Object& function, const Object& first, long long line) {
        if (auto* builtin = dynamic_cast<const Builtin*>(&function)) {
            if (const string error = builtin->particleCallError(first); !error.empty()) {
                throw RuntimeException(error, line);
            }
        }
    }
#undef HONGIK_NOINLINE
} // namespace

shared_ptr<Object> Evaluator::evalExpression(Expression* expression, Environment* environment) {
    if (auto* prefix_expression = dynamic_cast<PrefixExpression*>(expression)) {
        return evalPrefixExpression(prefix_expression, environment);
    }
    if (auto* infix_expression = dynamic_cast<InfixExpression*>(expression)) {
        return evalInfixExpression(infix_expression, environment);
    }
    if (auto* identifier_expression = dynamic_cast<IdentifierExpression*>(expression)) {
        return evalIdentifierExpression(identifier_expression, environment);
    }
    if (auto* call_expression = dynamic_cast<CallExpression*>(expression)) {
        return evalCallExpression(call_expression, environment);
    }
    if (auto* member_access = dynamic_cast<MemberAccessExpression*>(expression)) {
        return evalMemberAccessExpression(member_access, environment);
    }
    if (auto* possessive = dynamic_cast<PossessiveExpression*>(expression)) {
        return evalPossessiveExpression(possessive, environment);
    }
    if (auto* method_call = dynamic_cast<MethodCallExpression*>(expression)) {
        return evalMethodCallExpression(method_call, environment);
    }
    if (auto* lambda_expression = dynamic_cast<LambdaExpression*>(expression)) {
        return evalLambdaExpression(lambda_expression, environment);
    }
    if (auto* postfix_expression = dynamic_cast<PostfixExpression*>(expression)) {
        return evalPostfixExpression(postfix_expression, environment);
    }
    if (auto* index_expression = dynamic_cast<IndexExpression*>(expression)) {
        return evalIndexExpression(index_expression, environment);
    }
    if (auto* slice_expression = dynamic_cast<SliceExpression*>(expression)) {
        return evalSliceExpression(slice_expression, environment);
    }
    if (auto* integer_literal = dynamic_cast<IntegerLiteral*>(expression)) {
        return make_shared<Integer>(integer_literal->value);
    }
    if (auto* float_literal = dynamic_cast<FloatLiteral*>(expression)) {
        return make_shared<Float>(float_literal->value);
    }
    if (auto* boolean_literal = dynamic_cast<BooleanLiteral*>(expression)) {
        return make_shared<Boolean>(boolean_literal->value);
    }
    if (auto* string_literal = dynamic_cast<StringLiteral*>(expression)) {
        // 보간은 파서가 InterpolatedStringLiteral로 분리하므로 여기 값은 항상 글자 그대로다.
        return make_shared<String>(string_literal->value);
    }
    if (auto* interpolated = dynamic_cast<InterpolatedStringLiteral*>(expression)) {
        return evalInterpolatedString(interpolated, environment);
    }
    if (dynamic_cast<NullLiteral*>(expression)) {
        return make_shared<Null>();
    }
    if (auto* unpacked = dynamic_cast<UnpackedElement*>(expression)) {
        return unpackedElements->at(unpacked->index);
    }
    if (auto* tuple_literal = dynamic_cast<TupleLiteral*>(expression)) {
        return evalTupleLiteral(tuple_literal, environment);
    }
    if (auto* array_literal = dynamic_cast<ArrayLiteral*>(expression)) {
        return evalArrayLiteral(array_literal, environment);
    }
    if (auto* hashmap_literal = dynamic_cast<HashMapLiteral*>(expression)) {
        return evalHashMapLiteral(hashmap_literal, environment);
    }
    throw RuntimeException(expression->String() + " 알 수 없는 구문입니다.", current_line);
}

shared_ptr<Object> Evaluator::evalPrefixExpression(PrefixExpression* prefix_expression, Environment* environment) {
    current_line = prefix_expression->token->line;
    auto right   = eval(prefix_expression->right.get(), environment);
    return evalPrefixExpression(prefix_expression->token.get(), right);
}

shared_ptr<Object> Evaluator::evalInfixExpression(InfixExpression* infix_expression, Environment* environment) {
    current_line = infix_expression->token->line;

    // 단축 평가: && 와 || 연산자는 좌항 결과에 따라 우항을 평가하지 않을 수 있음
    if (infix_expression->token->type == TokenType::LOGICAL_AND) {
        auto left = eval(infix_expression->left.get(), environment);
        auto* lb  = dynamic_cast<Boolean*>(left.get());
        if (!lb) {
            throw RuntimeException(kLogicalOperandMessage, current_line);
        }
        if (!lb->value) {
            return make_shared<Boolean>(false);
        }
        auto right = eval(infix_expression->right.get(), environment);
        auto* rb   = dynamic_cast<Boolean*>(right.get());
        if (!rb) {
            throw RuntimeException(kLogicalOperandMessage, current_line);
        }
        return make_shared<Boolean>(rb->value);
    }
    if (infix_expression->token->type == TokenType::LOGICAL_OR) {
        auto left = eval(infix_expression->left.get(), environment);
        auto* lb  = dynamic_cast<Boolean*>(left.get());
        if (!lb) {
            throw RuntimeException(kLogicalOperandMessage, current_line);
        }
        if (lb->value) {
            return make_shared<Boolean>(true);
        }
        auto right = eval(infix_expression->right.get(), environment);
        auto* rb   = dynamic_cast<Boolean*>(right.get());
        if (!rb) {
            throw RuntimeException(kLogicalOperandMessage, current_line);
        }
        return make_shared<Boolean>(rb->value);
    }

    auto left  = eval(infix_expression->left.get(), environment);
    auto right = eval(infix_expression->right.get(), environment);
    return evalInfixExpression(infix_expression->token.get(), left, right);
}

vector<string> Evaluator::variableNames(const Environment* environment) {
    vector<string> names;
    for (; environment; environment = environment->outer.get()) {
        for (const auto& [name, value] : environment->store) {
            names.push_back(name);
        }
    }
    return names;
}

vector<string> Evaluator::knownNames(const Environment* environment) const {
    vector<string> names = variableNames(environment);
    const auto builtin   = builtinNames();
    names.insert(names.end(), builtin.begin(), builtin.end());
    return names;
}

shared_ptr<Object> Evaluator::evalIdentifierExpression(
    IdentifierExpression* identifier_expression, Environment* environment) {
    auto value = environment->Get(identifier_expression->name);
    if (value != nullptr) {
        return value;
    }

    if (builtins.contains(identifier_expression->name)) {
        return builtins[identifier_expression->name];
    }

    throw RuntimeException(unknownNameMessage(identifier_expression->name, knownNames(environment)), current_line);
}

shared_ptr<Object> Evaluator::evalCallExpression(CallExpression* call_expression, Environment* environment) {
    // 고차 함수 체크 (매핑, 걸러내기, 줄이기)
    if (auto* ident = dynamic_cast<IdentifierExpression*>(call_expression->function.get())) {
        if (isHigherOrderCall(ident->name, call_expression->arguments.size())
            && environment->Get(ident->name) == nullptr) {
            vector<shared_ptr<Object>> arguments;
            for (auto& argument : call_expression->arguments) {
                arguments.push_back(eval(argument.get(), environment));
            }
            return evalHigherOrderCall(ident->name, arguments);
        }
    }

    if (!call_expression->methodAdvice.empty()) {
        adviseMethod(*call_expression, environment);
    }
    auto function = eval(call_expression->function.get(), environment);

    vector<shared_ptr<Object>> arguments;
    for (auto& argument : call_expression->arguments) {
        arguments.push_back(eval(argument.get(), environment));
    }

    if (call_expression->withParticles) {
        checkParticleCall(*function, *arguments.front(), current_line);
    }

    static const string kUnnamed;
    auto* named = dynamic_cast<IdentifierExpression*>(call_expression->function.get());
    return applyFunction(function, arguments, named ? named->name : kUnnamed);
}

// 통장을 비우기: 부를 함수는 없고 앞말이 그 메서드를 가진 객체면, 이름을 찾지 못했다는 오류보다 먼저 알린다.
void Evaluator::adviseMethod(const CallExpression& call, Environment* environment) {
    const string& name = dynamic_cast<IdentifierExpression&>(*call.function).name;
    if (environment->Get(name) != nullptr) {
        return;
    }
    const auto owner = eval(call.arguments.front().get(), environment);
    auto* instance   = dynamic_cast<Instance*>(owner.get());
    if (!instance) {
        return;
    }
    const auto& methods = instance->classDef->methodNames;
    if (ranges::find(methods, name) != methods.end()) {
        throw RuntimeException(call.methodAdvice, current_line);
    }
}

shared_ptr<Object> Evaluator::evalMemberAccessExpression(
    MemberAccessExpression* member_access, Environment* environment) {
    auto obj = eval(member_access->object.get(), environment);
    return evalMemberAccess(obj, member_access->member);
}

shared_ptr<Object> Evaluator::evalPossessiveExpression(PossessiveExpression* possessive, Environment* environment) {
    auto owner         = eval(possessive->owner.get(), environment);
    const string& name = possessive->name->name;
    if (auto* instance = dynamic_cast<Instance*>(owner.get())) {
        if (auto field = instance->fields->Get(name)) {
            return field;
        }
        const auto& methods = instance->classDef->methodNames;
        if (ranges::find(methods, name) != methods.end()) {
            return evalMethodCall(owner, name, {}, environment);
        }
    }
    if (isHigherOrderCall(name, 1) && environment->Get(name) == nullptr) {
        return evalHigherOrderCall(name, {owner});
    }
    if (owner->type == ObjectType::HASH_MAP && !environment->Get(name) && !builtins.contains(name)) {
        throw RuntimeException(
            dictionaryNameMessage(static_cast<HashMap&>(*owner), name, knownNames(environment)), current_line);
    }
    auto function = eval(possessive->name.get(), environment);
    return applyFunction(function, {owner}, name);
}

shared_ptr<Object> Evaluator::evalMethodCallExpression(MethodCallExpression* method_call, Environment* environment) {
    auto obj = eval(method_call->object.get(), environment);
    vector<shared_ptr<Object>> args;
    for (auto& arg : method_call->arguments) {
        args.push_back(eval(arg.get(), environment));
    }
    return evalMethodCall(obj, method_call->method, args, environment);
}

shared_ptr<Object> Evaluator::evalLambdaExpression(LambdaExpression* lambda_expression, Environment* environment) {
    auto function            = make_shared<Function>();
    function->source         = current_source;
    function->parameterTypes = lambda_expression->parameterTypes;
    function->parameters     = lambda_expression->parameters;
    function->env            = captureEnvironment(environment);
    function->returnType     = lambda_expression->returnType;
    // Wrap the body expression in a return statement inside a block
    auto returnStmt        = make_shared<ReturnStatement>();
    returnStmt->expression = lambda_expression->body;
    auto block             = make_shared<BlockStatement>();
    block->statements.push_back(returnStmt);
    function->body = block;
    return function;
}

shared_ptr<Object> Evaluator::evalPostfixExpression(PostfixExpression* postfix_expression, Environment* environment) {
    const string& name = dynamic_cast<IdentifierExpression&>(*postfix_expression->left).name;
    auto before        = environment->Get(name);
    if (!before) {
        throw RuntimeException(unknownNameMessage(name, knownNames(environment)), current_line);
    }
    const bool increasing = postfix_expression->token->type == TokenType::INCREMENT;
    Token arithmetic      = *postfix_expression->token;
    arithmetic.type       = increasing ? TokenType::PLUS : TokenType::MINUS;
    arithmetic.text       = increasing ? "+" : "-";
    environment->Update(name, evalInfixExpression(&arithmetic, before, make_shared<Integer>(1)));
    return before; // 후위 연산: 변경 전 값 반환
}

shared_ptr<Object> Evaluator::evalIndexExpression(IndexExpression* index_expression, Environment* environment) {
    auto left  = eval(index_expression->name.get(), environment);
    auto index = eval(index_expression->index.get(), environment);
    return evalIndexExpression(left, index);
}

shared_ptr<Object> Evaluator::evalSliceExpression(SliceExpression* slice_expression, Environment* environment) {
    auto object              = eval(slice_expression->object.get(), environment);
    shared_ptr<Object> start = slice_expression->start ? eval(slice_expression->start.get(), environment) : nullptr;
    shared_ptr<Object> end   = slice_expression->end ? eval(slice_expression->end.get(), environment) : nullptr;
    return evalSliceExpression(object, start, end);
}

shared_ptr<Object> Evaluator::evalTupleLiteral(TupleLiteral* tuple_literal, Environment* environment) {
    auto tuple = make_shared<Tuple>();
    for (auto& elem : tuple_literal->elements) {
        tuple->elements.push_back(eval(elem.get(), environment));
    }
    return tuple;
}

shared_ptr<Object> Evaluator::evalArrayLiteral(ArrayLiteral* array_literal, Environment* environment) {
    auto array = make_shared<Array>();
    for (auto& element : array_literal->elements) {
        array->elements.push_back(eval(element.get(), environment));
    }
    return array;
}

shared_ptr<Object> Evaluator::evalHashMapLiteral(HashMapLiteral* hashmap_literal, Environment* environment) {
    auto hashmap = make_shared<HashMap>();
    for (size_t i = 0; i < hashmap_literal->keys.size(); i++) {
        auto key      = eval(hashmap_literal->keys[i].get(), environment);
        auto value    = eval(hashmap_literal->values[i].get(), environment);
        auto* str_key = dynamic_cast<String*>(key.get());
        if (!str_key) {
            throw RuntimeException(kDictionaryKeyMessage, current_line);
        }
        hashmap->pairs[str_key->value] = value;
    }
    return hashmap;
}

// "글자{식}글자" — 식을 차례로 평가해 ToString()(출력()과 같은 형식)으로 이어 붙인다.
// 보간 분해·이스케이프 규칙은 Parser::parseStringLiteral 참조.
shared_ptr<Object> Evaluator::evalInterpolatedString(InterpolatedStringLiteral* node, Environment* environment) {
    string result = node->literals.empty() ? string() : node->literals[0];
    for (size_t i = 0; i < node->expressions.size(); i++) {
        auto value = eval(node->expressions[i].get(), environment);
        result += value ? value->ToString() : string("없음");
        if (i + 1 < node->literals.size()) {
            result += node->literals[i + 1];
        }
    }
    return make_shared<String>(std::move(result));
}

shared_ptr<Object> Evaluator::evalInfixExpression(Token* token, shared_ptr<Object> left, shared_ptr<Object> right) {
    bool leftNull  = dynamic_cast<Null*>(left.get()) != nullptr;
    bool rightNull = dynamic_cast<Null*>(right.get()) != nullptr;
    if (leftNull || rightNull) {
        if (token->type == TokenType::EQUAL) {
            return make_shared<Boolean>(leftNull && rightNull);
        }
        if (token->type == TokenType::NOT_EQUAL) {
            return make_shared<Boolean>(!(leftNull && rightNull));
        }
        throw RuntimeException("없음(null) 값에 대해서는 == 와 != 비교만 지원합니다.", token->line);
    }

    if (left->type == ObjectType::INTEGER && right->type == ObjectType::INTEGER) {
        return evalIntegerInfixExpression(token, left, right);
    }
    const auto isNumber = [](ObjectType type) { return type == ObjectType::INTEGER || type == ObjectType::FLOAT; };
    if (isNumber(left->type) && isNumber(right->type)) {
        return evalFloatInfixExpression(token, left, right);
    }
    if (left->type == ObjectType::BOOLEAN && right->type == ObjectType::BOOLEAN) {
        return evalBooleanInfixExpression(token, left, right);
    }
    if (left->type == ObjectType::STRING && right->type == ObjectType::STRING) {
        return evalStringInfixExpression(token, left, right);
    }
    if (token->type == TokenType::PLUS && left->type == ObjectType::ARRAY && right->type == ObjectType::ARRAY) {
        return Array::joined(static_cast<const Array&>(*left), static_cast<const Array&>(*right));
    }

    if ((token->type == TokenType::EQUAL || token->type == TokenType::NOT_EQUAL)
        && isComparableByEquality(*left, *right)) {
        return make_shared<Boolean>(valuesEqual(*left, *right) == (token->type == TokenType::EQUAL));
    }

    throw RuntimeException(operandTypeMessage(left->type, token->text, right->type), token->line);
}

shared_ptr<Object> Evaluator::evalIntegerInfixExpression(
    Token* token, shared_ptr<Object> left, shared_ptr<Object> right) {
    auto* left_integer  = dynamic_cast<Integer*>(left.get());
    auto* right_integer = dynamic_cast<Integer*>(right.get());
    if (!left_integer || !right_integer) {
        throw RuntimeException("정수 연산의 피연산자가 올바르지 않습니다.", token->line);
    }
    long long lv = left_integer->value;
    long long rv = right_integer->value;

    if (token->type == TokenType::PLUS || token->type == TokenType::MINUS || token->type == TokenType::ASTERISK) {
        return make_shared<Integer>(checkedIntegerArithmetic(token->type, lv, rv, token->line));
    }
    if (token->type == TokenType::SLASH) {
        if (rv == 0) {
            throw RuntimeException("0으로 나눌 수 없습니다.", token->line);
        }
        if (auto quotient = checked_int::div(lv, rv)) {
            return make_shared<Integer>(*quotient);
        }
        throw RuntimeException(checked_int::kOverflowMessage, token->line);
    }
    if (token->type == TokenType::PERCENT) {
        if (rv == 0) {
            throw RuntimeException("0으로 나눌 수 없습니다.", token->line);
        }
        return make_shared<Integer>(checked_int::mod(lv, rv));
    }
    if (token->type == TokenType::POWER) {
        // 음수 지수이거나 정수로 넘치면 double 경로로 폴백한다 (VM::binaryOp와 같은 checked_int::pow).
        if (rv >= 0) {
            if (auto exact = checked_int::pow(lv, rv)) {
                return make_shared<Integer>(*exact);
            }
        }
        return make_shared<Float>(std::pow(static_cast<double>(lv), static_cast<double>(rv)));
    }
    if (token->type == TokenType::BITWISE_AND) {
        return make_shared<Integer>(lv & rv);
    }
    if (token->type == TokenType::BITWISE_OR) {
        return make_shared<Integer>(lv | rv);
    }
    if (token->type == TokenType::EQUAL) {
        return make_shared<Boolean>(lv == rv);
    }
    if (token->type == TokenType::NOT_EQUAL) {
        return make_shared<Boolean>(lv != rv);
    }
    if (token->type == TokenType::LESS_THAN) {
        return make_shared<Boolean>(lv < rv);
    }
    if (token->type == TokenType::GREATER_THAN) {
        return make_shared<Boolean>(lv > rv);
    }
    if (token->type == TokenType::LESS_EQUAL) {
        return make_shared<Boolean>(lv <= rv);
    }
    if (token->type == TokenType::GREATER_EQUAL) {
        return make_shared<Boolean>(lv >= rv);
    }

    throw RuntimeException("정수 연산을 지원하지 않는 연산자입니다.", token->line);
}

shared_ptr<Object> Evaluator::evalFloatInfixExpression(
    Token* token, shared_ptr<Object> left, shared_ptr<Object> right) {
    const auto toDouble = [](const Object& number) {
        auto* integer = dynamic_cast<const Integer*>(&number);
        return integer ? static_cast<double>(integer->value) : static_cast<const Float&>(number).value;
    };
    const double lv = toDouble(*left);
    const double rv = toDouble(*right);

    if (token->type == TokenType::PLUS) {
        return make_shared<Float>(lv + rv);
    }
    if (token->type == TokenType::MINUS) {
        return make_shared<Float>(lv - rv);
    }
    if (token->type == TokenType::ASTERISK) {
        return make_shared<Float>(lv * rv);
    }
    if (token->type == TokenType::SLASH) {
        if (rv == 0.0) {
            throw RuntimeException("0으로 나눌 수 없습니다.", token->line);
        }
        return make_shared<Float>(lv / rv);
    }
    if (token->type == TokenType::PERCENT) {
        if (rv == 0.0) {
            throw RuntimeException("0으로 나눌 수 없습니다.", token->line);
        }
        return make_shared<Float>(std::fmod(lv, rv));
    }
    if (token->type == TokenType::POWER) {
        return make_shared<Float>(std::pow(lv, rv));
    }
    if (token->type == TokenType::EQUAL) {
        return make_shared<Boolean>(lv == rv);
    }
    if (token->type == TokenType::NOT_EQUAL) {
        return make_shared<Boolean>(lv != rv);
    }
    if (token->type == TokenType::LESS_THAN) {
        return make_shared<Boolean>(lv < rv);
    }
    if (token->type == TokenType::GREATER_THAN) {
        return make_shared<Boolean>(lv > rv);
    }
    if (token->type == TokenType::LESS_EQUAL) {
        return make_shared<Boolean>(lv <= rv);
    }
    if (token->type == TokenType::GREATER_EQUAL) {
        return make_shared<Boolean>(lv >= rv);
    }

    throw RuntimeException(operandTypeMessage(left->type, token->text, right->type), token->line);
}

shared_ptr<Object> Evaluator::evalBooleanInfixExpression(
    Token* token, shared_ptr<Object> left, shared_ptr<Object> right) {
    auto* lb = dynamic_cast<Boolean*>(left.get());
    auto* rb = dynamic_cast<Boolean*>(right.get());
    if (!lb || !rb) {
        throw RuntimeException("논리 연산의 피연산자가 올바르지 않습니다.", token->line);
    }

    if (token->type == TokenType::LOGICAL_AND) {
        return make_shared<Boolean>(lb->value && rb->value);
    }
    if (token->type == TokenType::LOGICAL_OR) {
        return make_shared<Boolean>(lb->value || rb->value);
    }
    if (token->type == TokenType::EQUAL) {
        return make_shared<Boolean>(lb->value == rb->value);
    }
    if (token->type == TokenType::NOT_EQUAL) {
        return make_shared<Boolean>(lb->value != rb->value);
    }

    throw RuntimeException(operandTypeMessage(left->type, token->text, right->type), token->line);
}

shared_ptr<Object> Evaluator::evalStringInfixExpression(
    Token* token, shared_ptr<Object> left, shared_ptr<Object> right) {
    auto* ls = dynamic_cast<String*>(left.get());
    auto* rs = dynamic_cast<String*>(right.get());
    if (!ls || !rs) {
        throw RuntimeException("문자열 연산의 피연산자가 올바르지 않습니다.", token->line);
    }

    if (token->type == TokenType::PLUS) {
        return make_shared<String>(ls->value + rs->value);
    }
    if (token->type == TokenType::EQUAL) {
        return make_shared<Boolean>(ls->value == rs->value);
    }
    if (token->type == TokenType::NOT_EQUAL) {
        return make_shared<Boolean>(ls->value != rs->value);
    }
    // 문자열 사전순 비교 (런타임 일관성 D3 — VM binaryOp와 동일: std::string byte-wise)
    if (token->type == TokenType::LESS_THAN) {
        return make_shared<Boolean>(ls->value < rs->value);
    }
    if (token->type == TokenType::GREATER_THAN) {
        return make_shared<Boolean>(ls->value > rs->value);
    }
    if (token->type == TokenType::LESS_EQUAL) {
        return make_shared<Boolean>(ls->value <= rs->value);
    }
    if (token->type == TokenType::GREATER_EQUAL) {
        return make_shared<Boolean>(ls->value >= rs->value);
    }

    throw RuntimeException(operandTypeMessage(left->type, token->text, right->type), token->line);
}

shared_ptr<Object> Evaluator::evalIndexExpression(shared_ptr<Object> left, shared_ptr<Object> index) {
    if (left->type == ObjectType::ARRAY && index->type == ObjectType::INTEGER) {
        return evalArrayIndexExpression(left, index);
    }
    if (left->type == ObjectType::STRING && index->type == ObjectType::INTEGER) {
        return evalStringIndexExpression(left, index);
    }
    if (left->type == ObjectType::HASH_MAP && index->type == ObjectType::STRING) {
        return evalHashMapIndexExpression(left, index);
    }
    if (left->type == ObjectType::TUPLE && index->type == ObjectType::INTEGER) {
        auto* tuple               = dynamic_cast<Tuple*>(left.get());
        auto* idx                 = dynamic_cast<Integer*>(index.get());
        const auto size           = static_cast<long long>(tuple->elements.size());
        const long long actualIdx = idx->value < 0 ? idx->value + size : idx->value;
        if (actualIdx < 0 || actualIdx >= size) {
            throw RuntimeException(indexRangeMessage("튜플", idx->value, tuple->elements.size()), current_line);
        }
        return tuple->elements[actualIdx];
    }
    switch (left->type) {
    case ObjectType::ARRAY:
        throw RuntimeException(indexTypeMessage("배열"), current_line);
    case ObjectType::STRING:
        throw RuntimeException(indexTypeMessage("문자열"), current_line);
    case ObjectType::TUPLE:
        throw RuntimeException(indexTypeMessage("튜플"), current_line);
    case ObjectType::HASH_MAP:
        throw RuntimeException(kDictionaryKeyMessage, current_line);
    default:
        throw RuntimeException("인덱스 연산이 지원되지 않는 형식입니다.", current_line);
    }
}

shared_ptr<Object> Evaluator::evalArrayIndexExpression(shared_ptr<Object> array, shared_ptr<Object> index) {
    auto* arr           = dynamic_cast<Array*>(array.get());
    auto* idx           = dynamic_cast<Integer*>(index.get());
    long long actualIdx = idx->value;
    if (actualIdx < 0) {
        actualIdx = static_cast<long long>(arr->elements.size()) + actualIdx;
    }
    if (0 <= actualIdx && actualIdx < static_cast<long long>(arr->elements.size())) {
        return arr->elements[actualIdx];
    }
    throw RuntimeException(indexRangeMessage("배열", idx->value, arr->elements.size()), current_line);
}

shared_ptr<Object> Evaluator::evalStringIndexExpression(shared_ptr<Object> str, shared_ptr<Object> index) {
    auto* s             = dynamic_cast<String*>(str.get());
    auto* idx           = dynamic_cast<Integer*>(index.get());
    long long len       = static_cast<long long>(utf8::codePointCount(s->value));
    long long actualIdx = idx->value;
    if (actualIdx < 0) {
        actualIdx = len + actualIdx;
    }
    if (actualIdx < 0 || actualIdx >= len) {
        throw RuntimeException(indexRangeMessage("문자열", idx->value, static_cast<size_t>(len)), current_line);
    }
    return make_shared<String>(utf8::nthCodePoint(s->value, static_cast<size_t>(actualIdx)));
}

shared_ptr<Object> Evaluator::evalHashMapIndexExpression(shared_ptr<Object> hashmap, shared_ptr<Object> key) {
    auto* m = dynamic_cast<HashMap*>(hashmap.get());
    auto* k = dynamic_cast<String*>(key.get());
    auto it = m->pairs.find(k->value);
    if (it == m->pairs.end()) {
        throw RuntimeException(missingKeyMessage(k->value), current_line);
    }
    return it->second;
}

shared_ptr<Object> Evaluator::evalSliceExpression(
    shared_ptr<Object> object, shared_ptr<Object> startObj, shared_ptr<Object> endObj) {
    long long s = 0;
    long long e = 0;
    if (object->type == ObjectType::ARRAY) {
        auto* arr     = dynamic_cast<Array*>(object.get());
        long long len = static_cast<long long>(arr->elements.size());
        if (const char* err = slice_utils::normalizeSliceBounds(startObj.get(), endObj.get(), len, s, e)) {
            throw RuntimeException(err, current_line);
        }
        if (s >= e) {
            return make_shared<Array>();
        }

        auto result = make_shared<Array>();
        for (long long i = s; i < e; i++) {
            result->elements.push_back(arr->elements[i]);
        }
        return result;
    }
    if (object->type == ObjectType::STRING) {
        auto* str     = dynamic_cast<String*>(object.get());
        long long len = static_cast<long long>(utf8::codePointCount(str->value));
        if (const char* err = slice_utils::normalizeSliceBounds(startObj.get(), endObj.get(), len, s, e)) {
            throw RuntimeException(err, current_line);
        }
        if (s >= e) {
            return make_shared<String>("");
        }

        return make_shared<String>(
            utf8::substringCodePoints(str->value, static_cast<size_t>(s), static_cast<size_t>(e)));
    }
    throw RuntimeException("슬라이스 연산이 지원되지 않는 형식입니다.", current_line);
}

shared_ptr<Object> Evaluator::evalPrefixExpression(Token* token, shared_ptr<Object> right) {
    if (token->type == TokenType::MINUS) {
        return evalMinusPrefixExpression(right);
    }
    if (token->type == TokenType::BANG) {
        return evalBangPrefixExpression(right);
    }
    throw RuntimeException("지원하지 않는 전위 연산자입니다.", token->line);
}

shared_ptr<Object> Evaluator::evalMinusPrefixExpression(shared_ptr<Object> right) {
    if (auto integer = dynamic_cast<Integer*>(right.get())) {
        return make_shared<Integer>(checkedIntegerNegate(integer->value, current_line));
    }
    if (auto float_obj = dynamic_cast<Float*>(right.get())) {
        return make_shared<Float>(-float_obj->value);
    }
    throw RuntimeException("'-' 전위 연산자가 지원되지 않는 타입입니다.", current_line);
}

shared_ptr<Object> Evaluator::evalBangPrefixExpression(shared_ptr<Object> right) {
    if (auto boolean = dynamic_cast<Boolean*>(right.get())) {
        return make_shared<Boolean>(!boolean->value);
    }
    throw RuntimeException(kNotBooleanMessage, current_line);
}

shared_ptr<Object> Evaluator::evalMemberAccess(shared_ptr<Object> obj, const string& member) {
    // 내장 타입의 길이 프로퍼티 지원
    if (member == "길이" && takesDotCalls(*obj)) {
        return callBuiltin(*builtins.at("길이"), {obj});
    }

    if (auto* instance = dynamic_cast<Instance*>(obj.get())) {
        auto value = instance->fields->Get(member);
        if (value != nullptr) {
            return value;
        }
        // 부모 클래스 체인에서 필드 존재 여부 확인 (상속)
        // 부모 필드는 instantiateClass에서 이미 instance->fields에 초기화됨
        auto parentDef = instance->classDef->parent;
        while (parentDef) {
            for (size_t i = 0; i < parentDef->fieldNames.size(); i++) {
                if (parentDef->fieldNames[i] == member) {
                    auto val = instance->fields->Get(member);
                    return val ? val : make_shared<Null>();
                }
            }
            parentDef = parentDef->parent;
        }
        throw RuntimeException("인스턴스에 '" + member + "' 필드가 존재하지 않습니다.", current_line);
    }
    throwNoMember(*obj, member, /*called=*/false);
}

shared_ptr<Object> Evaluator::evalMethodCall(
    shared_ptr<Object> obj, const string& method, vector<shared_ptr<Object>> arguments, Environment* environment) {
    // 내장 타입에 대한 메서드 호출 지원
    if (dynamic_cast<Array*>(obj.get()) && isHigherOrderCall(method, arguments.size() + 1)) {
        arguments.insert(arguments.begin(), obj);
        return evalHigherOrderCall(method, arguments);
    }
    // String 메서드
    if (dynamic_cast<String*>(obj.get()) || dynamic_cast<Array*>(obj.get()) || dynamic_cast<HashMap*>(obj.get())
        || dynamic_cast<Tuple*>(obj.get())) {
        {
            auto builtinIt = builtins.find(method);
            if (builtinIt != builtins.end()) {
                // obj를 첫 번째 인자로 삽입
                vector<shared_ptr<Object>> allArgs;
                allArgs.push_back(obj);
                allArgs.insert(allArgs.end(), arguments.begin(), arguments.end());
                return callBuiltin(*builtinIt->second, allArgs);
            }
        }
    }

    if (auto instance = dynamic_pointer_cast<Instance>(obj)) {
        const auto self = instance->self ? instance->self : instance;
        if (method == "생성" && instance->classDef->constructorBody) {
            runConstructor(*instance->classDef, self, std::move(arguments));
            return self;
        }
        // 현재 클래스에서 메서드 검색 (상속된 메서드 포함 - 이미 classDef에 복사됨)
        for (size_t i = 0; i < instance->classDef->methodNames.size(); i++) {
            if (instance->classDef->methodNames[i] == method) {
                auto* fn = instance->classDef->methods[i].get();

                auto methodEnv = make_shared<Environment>(fn->env);
                methodEnv->Set("자기", self);
                const ClassDef* definingClass = instance->classDef.get();
                while (definingClass->parent
                       && ranges::find(definingClass->parent->methods, instance->classDef->methods[i])
                              != definingClass->parent->methods.end()) {
                    definingClass = definingClass->parent.get();
                }
                bindParent(methodEnv.get(), self, definingClass);
                checkArguments("메서드 '" + method + "'", "메서드 '" + method + "'", fn->parameterTypes, fn->parameters,
                    fn->parameterOptionals, fn->defaultValues, methodEnv.get(), fn->source, arguments);

                for (size_t j = 0; j < fn->parameters.size(); j++) {
                    methodEnv->Declare(
                        fn->parameters[j]->name, arguments[j], fn->parameterTypes[j]->text, fn->parameterOptionals[j]);
                }

                return runFunctionBody(fn, methodEnv.get());
            }
        }
        // 메서드가 없으면 함수를 담은 필드인지 본다: 단추.할일(…)
        if (auto field = instance->fields->Get(method); field && field->type != ObjectType::NULL_OBJ) {
            return applyFunction(field, arguments);
        }
        throw RuntimeException("인스턴스에 '" + method + "' 메서드가 존재하지 않습니다.", current_line);
    }
    throwNoMember(*obj, method, /*called=*/true);
}

void Evaluator::throwNoMember(const Object& owner, const string& name, bool called) const {
    const auto declared = environment->store.find(name);
    const bool isDeclaredFunction =
        declared != environment->store.end() && declared->second->type == ObjectType::FUNCTION;
    throw RuntimeException(noMemberMessage(owner, name, called, isDeclaredFunction), current_line);
}

// '부모'는 같은 필드를 나눠 쓰면서 클래스만 한 단계 위인 인스턴스다. 물려받은 코드가 다시 자기 자신을 부르지
// 않도록, 객체의 클래스가 아니라 코드를 정의한 클래스의 부모를 묶는다.
void Evaluator::bindParent(Environment* environment, const shared_ptr<Instance>& self, const ClassDef* definingClass) {
    if (!definingClass->parent) {
        return;
    }
    auto parentInstance      = make_shared<Instance>();
    parentInstance->classDef = definingClass->parent;
    parentInstance->fields   = self->fields;
    parentInstance->self     = self;
    environment->Set("부모", parentInstance);
}

// 기준 함수를 받은 '정렬'도 사용자 함수를 부르므로 고차 함수로 다룬다.
bool Evaluator::isHigherOrderCall(const string& name, size_t argumentCount) {
    return (name == "정렬" && argumentCount == 2) || BuiltinRegistry::specialOperatorNames().contains(name);
}

// 고차 함수 구현
shared_ptr<Object> Evaluator::evalHigherOrderCall(const string& name, vector<shared_ptr<Object>> arguments) {
    if (name == "매핑") {
        if (arguments.size() != 2) {
            throw RuntimeException("매핑 함수는 인자를 2개 받습니다 (배열, 함수).", current_line);
        }
        auto* arr = dynamic_cast<Array*>(arguments[0].get());
        if (!arr) {
            throw RuntimeException("매핑 함수의 첫 번째 인자는 배열이어야 합니다.", current_line);
        }
        const auto elements = arr->elements; // 콜백이 원본 배열을 바꿔도 안전하도록 복사해 돈다
        auto result         = make_shared<Array>();
        for (const auto& elem : elements) {
            result->elements.push_back(applyFunction(arguments[1], {elem}));
        }
        return result;
    }
    if (name == "정렬") {
        auto* arr = dynamic_cast<Array*>(arguments[0].get());
        if (!arr) {
            throw RuntimeException("정렬 함수의 첫 번째 인자는 배열이어야 합니다.", current_line);
        }
        const auto elements = arr->elements;
        vector<shared_ptr<Object>> keys;
        for (const auto& element : elements) {
            keys.push_back(applyFunction(arguments[1], {element}));
        }
        return sortedByKeys(elements, keys);
    }
    if (name == "걸러내기") {
        if (arguments.size() != 2) {
            throw RuntimeException("걸러내기 함수는 인자를 2개 받습니다 (배열, 함수).", current_line);
        }
        auto* arr = dynamic_cast<Array*>(arguments[0].get());
        if (!arr) {
            throw RuntimeException("걸러내기 함수의 첫 번째 인자는 배열이어야 합니다.", current_line);
        }
        const auto elements = arr->elements; // 콜백이 원본 배열을 바꿔도 안전하도록 복사해 돈다
        auto result         = make_shared<Array>();
        for (const auto& elem : elements) {
            auto cond     = applyFunction(arguments[1], {elem});
            auto* boolVal = dynamic_cast<Boolean*>(cond.get());
            if (!boolVal) {
                throw RuntimeException("걸러내기 함수의 조건은 논리 값을 돌려줘야 합니다.", current_line);
            }
            if (boolVal->value) {
                result->elements.push_back(elem);
            }
        }
        return result;
    }
    if (name == "줄이기") {
        if (arguments.size() != 3) {
            throw RuntimeException("줄이기 함수는 인자를 3개 받습니다 (배열, 함수, 초기값).", current_line);
        }
        auto* arr = dynamic_cast<Array*>(arguments[0].get());
        if (!arr) {
            throw RuntimeException("줄이기 함수의 첫 번째 인자는 배열이어야 합니다.", current_line);
        }
        const auto elements = arr->elements; // 콜백이 원본 배열을 바꿔도 안전하도록 복사해 돈다
        auto accumulator    = arguments[2];
        for (const auto& elem : elements) {
            accumulator = applyFunction(arguments[1], {accumulator, elem});
        }
        return accumulator;
    }
    throw RuntimeException("알 수 없는 고차 함수: " + name, current_line);
}
