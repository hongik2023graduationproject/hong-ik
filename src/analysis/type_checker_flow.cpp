// TypeChecker — 실행 흐름에 따라 달라지는 좁힘 (spec D3): 가지, 반복문, 함수, 담은 값.
#include "analysis/type_checker.h"
#include "analysis/type_checker_util.h"
#include <algorithm>
#include <optional>
#include <utility>

using type_checker_util::isPrimKind;

TypeChecker::Narrowings& TypeChecker::narrowingsAt(size_t depth) {
    return depth == 0 ? globalNarrowed_ : scopes_[depth - 1].narrowed;
}

TypeChecker::Narrowings& TypeChecker::currentNarrowings() {
    return narrowingsAt(scopes_.size());
}

namespace {
    // 필드 자리는 ".지금.다음"처럼 적는다. 변수 이름과 겹치지 않고, 지도에서 한데 모여 한 번에 지울 수 있다.
    std::string placeOf(const std::string& owner, const std::string& field) {
        return "." + owner + "." + field;
    }

    std::string variableIn(const std::string& place) {
        return place.starts_with('.') ? place.substr(1, place.find('.', 1) - 1) : place;
    }

    template <typename Map>
    void eraseStartingWith(Map& map, const std::string& prefix) {
        const auto first = map.lower_bound(prefix);
        auto last        = first;
        while (last != map.end() && last->first.starts_with(prefix)) {
            ++last;
        }
        map.erase(first, last);
    }
} // namespace

const TypeChecker::Narrowed* TypeChecker::findNarrowed(const Flow& flow, const std::string& name) const {
    const size_t declared = declaredDepth(variableIn(name));
    for (size_t depth = flow.size(); depth-- > declared;) {
        if (auto found = flow[depth].find(name); found != flow[depth].end()) {
            return &found->second;
        }
    }
    return nullptr;
}

TypeChecker::Flow TypeChecker::currentFlow() {
    Flow flow;
    for (size_t depth = 0; depth <= scopes_.size(); depth++) {
        flow.push_back(narrowingsAt(depth));
    }
    return flow;
}

void TypeChecker::restoreFlow(Flow flow) {
    for (size_t depth = 0; depth < flow.size(); depth++) {
        narrowingsAt(depth) = std::move(flow[depth]);
    }
}

namespace {
    // 두 타입의 값을 모두 담는 쪽. 어느 쪽도 아니면 nullptr
    std::shared_ptr<Type> widerOf(const std::shared_ptr<Type>& left, const std::shared_ptr<Type>& right) {
        return left->isAssignableFrom(*right) ? left : right->isAssignableFrom(*left) ? right : nullptr;
    }
} // namespace

TypeChecker::Narrowings TypeChecker::join(const Narrowings& left, const Narrowings& right) {
    Narrowings joined;
    for (const auto& [name, narrowed] : left) {
        const auto other = right.find(name);
        const auto type  = other == right.end() ? nullptr : widerOf(narrowed.type, other->second.type);
        if (type) {
            joined[name] = {type, narrowed.byValue || other->second.byValue};
        }
    }
    return joined;
}

TypeChecker::Flow TypeChecker::join(const Flow& left, const Flow& right) const {
    Flow joined;
    for (size_t depth = 0; depth < left.size(); depth++) {
        joined.push_back(join(left[depth], right[depth]));
    }
    // 한쪽은 가지 안에서, 다른 쪽은 그전에 알았으면 깊이가 다르다. 지금 스코프에 적는다.
    for (const auto& narrowings : left) {
        for (const auto& [name, unused] : narrowings) {
            const auto* before = findNarrowed(left, name);
            const auto* after  = findNarrowed(right, name);
            const auto type    = before && after ? widerOf(before->type, after->type) : nullptr;
            if (type && !findNarrowed(joined, name)) {
                joined.back()[name] = {type, before->byValue || after->byValue};
            }
        }
    }
    return joined;
}

TypeChecker::Branch TypeChecker::checkBranch(
    Narrowings narrowed, const std::function<void()>& checkBody, const BlockStatement* body) {
    const auto before = currentFlow();
    pushScope();
    currentNarrowings() = std::move(narrowed);
    checkBody();
    auto scope = std::move(scopes_.back());
    popScope();
    for (const auto& [name, known] : scope.narrowed) {
        if (!scope.vars.contains(variableIn(name))) {
            currentNarrowings().insert_or_assign(name, known);
        }
    }
    Branch branch{currentFlow(), alwaysLeaves(body)};
    restoreFlow(before);
    return branch;
}

TypeChecker::Branch TypeChecker::checkBranch(Narrowings narrowed, const std::shared_ptr<BlockStatement>& body) {
    return checkBranch(std::move(narrowed), [&] { checkStatement(body); }, body.get());
}

void TypeChecker::continueAfter(const std::vector<Branch>& branches) {
    std::optional<Flow> after;
    Flow anywhere = currentFlow(); // 빠져나간 가지까지 모두 맞는 좁힘
    for (const auto& branch : branches) {
        if (!branch.leaves) {
            after = after ? join(*after, branch.end) : branch.end;
        }
        for (size_t depth = 0; depth < flowDepth_; depth++) {
            anywhere[depth] = join(anywhere[depth], branch.end[depth]);
        }
    }
    if (after) {
        std::move(after->begin() + static_cast<std::ptrdiff_t>(flowDepth_), after->end(),
            anywhere.begin() + static_cast<std::ptrdiff_t>(flowDepth_));
    }
    restoreFlow(std::move(anywhere));
}

void TypeChecker::checkFlowBody(const std::shared_ptr<BlockStatement>& body) {
    const size_t outerDepth = std::exchange(flowDepth_, scopes_.size());
    checkStatement(body);
    flowDepth_ = outerDepth;
}

void TypeChecker::checkRepeated(const std::function<void()>& checkBody) {
    // 다시 검사하는 횟수는 겹칠 때마다 곱해진다. 더 깊은 본문은 밖에서 담은 값을 모르는 것으로 보고 한 번만 검사한다.
    constexpr size_t kMaxRecheckedDepth = 4;
    if (repeatDepth_ >= kMaxRecheckedDepth) {
        for (size_t depth = 0; depth <= scopes_.size(); depth++) {
            std::erase_if(narrowingsAt(depth), [](const auto& entry) { return entry.second.byValue; });
        }
    }
    repeatDepth_++;
    const auto known = diagnostics_.size();
    // 본문이 '자기.필드'에 처음 담으면 그 필드를 클래스에 적는다. 다시 검사할 때는 적기 전으로 되돌린다.
    const auto ownClass = classInfos_.find(currentClassName_);
    const auto fields   = ownClass == classInfos_.end() ? TypesByName{} : ownClass->second.fields;
    Flow before         = currentFlow();
    for (bool changed = true; changed;) {
        checkBody();
        changed = false;
        for (size_t depth = 0; depth < before.size(); depth++) {
            changed |= std::erase_if(before[depth], [&](const auto& entry) {
                return entry.second.byValue && !narrowingsAt(depth).contains(entry.first);
            }) > 0;
        }
        if (changed) {
            diagnostics_.resize(known);
            if (ownClass != classInfos_.end()) {
                ownClass->second.fields = fields;
            }
            restoreFlow(before);
        }
    }
    repeatDepth_--;
}

void TypeChecker::checkFunctionScope(const std::function<void()>& checkBody) {
    const auto before       = currentFlow();
    const size_t outerScope = functionScope_;
    for (size_t depth = 0; depth < before.size(); depth++) {
        std::erase_if(narrowingsAt(depth), [](const auto& entry) { return entry.second.byValue; });
    }
    pushScope();
    functionScope_ = scopes_.size();
    checkBody();
    popScope();
    functionScope_ = outerScope;

    for (size_t depth = 0; depth < before.size(); depth++) {
        for (const auto& [name, narrowed] : before[depth]) {
            if (narrowed.byValue) {
                narrowingsAt(depth)[name] = narrowed;
            }
        }
    }
}

bool TypeChecker::mayBeNothing(const Type& type) {
    return dynamic_cast<const AnyType*>(&type) || dynamic_cast<const NeverType*>(&type)
        || dynamic_cast<const OptionalType*>(&type) || isPrimKind(type, ObjectType::NULL_OBJ);
}

// 멤버의 타입만으로는 모른다. 필드는 읽을 때 '?'를 벗기고, 채우지 않은 필드는 '없음'이다.
bool TypeChecker::mayBeNothing(const Expression& value, const Type& type) {
    if (auto* unpacked = dynamic_cast<const UnpackedElement*>(&value)) {
        return !unpacked->written || mayBeNothing(*unpacked->written, type);
    }
    if (const auto place = fieldPlace(&value); !place.empty()) {
        for (size_t depth = declaredDepth(variableIn(place)); depth <= scopes_.size(); depth++) {
            if (narrowingsAt(depth).contains(place)) {
                return false;
            }
        }
    }
    if (mayBeNothing(type)) {
        return true;
    }
    const auto isUnsureMember = [this](const std::shared_ptr<Expression>& owner, const std::string& name) {
        const auto ownerType = typeWithoutDiagnostics(owner);
        auto* instance       = dynamic_cast<const InstanceType*>(ownerType.get());
        return instance && memberMayBeNothing(instance->className, name);
    };
    if (auto* field = dynamic_cast<const MemberAccessExpression*>(&value)) {
        return isUnsureMember(field->object, field->member);
    }
    if (auto* call = dynamic_cast<const MethodCallExpression*>(&value)) {
        return isUnsureMember(call->object, call->method);
    }
    auto* possessive = dynamic_cast<const PossessiveExpression*>(&value);
    return possessive && isUnsureMember(possessive->owner, possessive->name->name);
}

void TypeChecker::narrowByValue(const std::string& name, const Expression& value, const Type& type) {
    const bool empties    = mayBeNothing(value, type);
    const size_t declared = declaredDepth(name);
    if (empties && declared < functionScope_) {
        emptiedInFunctions_.insert(name);
    }
    for (size_t depth = declared; depth <= scopes_.size(); depth++) {
        auto& narrowings = narrowingsAt(depth);
        eraseStartingWith(narrowings, placeOf(name, ""));
        const auto found = narrowings.find(name);
        if (found == narrowings.end()) {
            continue;
        }
        if (empties || !found->second.type->isAssignableFrom(type)) {
            narrowings.erase(found);
        } else {
            found->second.byValue = true;
        }
    }
    auto known     = lookup(name);
    auto* optional = dynamic_cast<OptionalType*>(known.get());
    if (optional && !empties) {
        currentNarrowings()[name] = {optional->inner, true};
    }
}

std::string TypeChecker::fieldPlace(const Expression* expression) {
    if (auto* member = dynamic_cast<const MemberAccessExpression*>(expression)) {
        auto* owner = dynamic_cast<const IdentifierExpression*>(member->object.get());
        return owner ? placeOf(owner->name, member->member) : "";
    }
    auto* possessive    = dynamic_cast<const PossessiveExpression*>(expression);
    auto* owner         = possessive ? dynamic_cast<const IdentifierExpression*>(possessive->owner.get()) : nullptr;
    const auto type     = owner ? lookup(owner->name) : nullptr;
    auto* instance      = dynamic_cast<const InstanceType*>(type.get());
    const bool hasField = instance && lookupField(instance->className, possessive->name->name);
    return hasField ? placeOf(owner->name, possessive->name->name) : "";
}

void TypeChecker::forgetFieldsNamed(const std::string& field) {
    for (size_t depth = 0; depth <= scopes_.size(); depth++) {
        auto& narrowings = narrowingsAt(depth);
        for (auto place = narrowings.lower_bound("."); place != narrowings.end() && place->first.starts_with('.');) {
            place = place->first == placeOf(variableIn(place->first), field) ? narrowings.erase(place) : ++place;
        }
    }
}

void TypeChecker::forgetValuesAfterCall() {
    callsSeen_++;
    for (size_t depth = 0; depth <= scopes_.size(); depth++) {
        eraseStartingWith(narrowingsAt(depth), ".");
    }
    for (const auto& name : functionScope_ > 0 ? emptiedAnywhere_ : emptiedInFunctions_) {
        for (size_t depth = declaredDepth(name); depth <= scopes_.size(); depth++) {
            auto& narrowings = narrowingsAt(depth);
            if (const auto found = narrowings.find(name); found != narrowings.end() && found->second.byValue) {
                narrowings.erase(found);
            }
        }
    }
}

// 실행이 이 문장 다음으로 넘어가지 않는가? 리턴·계속·중단·오류내기로 늘 끝나는 본문을 찾는다.
bool TypeChecker::alwaysLeaves(const Statement* statement) {
    if (dynamic_cast<const ReturnStatement*>(statement) || dynamic_cast<const BreakStatement*>(statement)
        || dynamic_cast<const ContinueStatement*>(statement)) {
        return true;
    }
    if (auto* expression = dynamic_cast<const ExpressionStatement*>(statement)) {
        auto* call   = dynamic_cast<const CallExpression*>(expression->expression.get());
        auto* callee = call ? dynamic_cast<const IdentifierExpression*>(call->function.get()) : nullptr;
        auto type    = callee ? lookup(callee->name) : nullptr;
        auto* raises = dynamic_cast<const BuiltinFunctionType*>(type.get());
        return raises && dynamic_cast<const NeverType*>(raises->ret.get());
    }
    if (auto* block = dynamic_cast<const BlockStatement*>(statement)) {
        return std::any_of(block->statements.begin(), block->statements.end(),
            [this](const auto& inner) { return alwaysLeaves(inner.get()); });
    }
    if (auto* branch = dynamic_cast<const IfStatement*>(statement)) {
        return alwaysLeaves(branch->consequence.get()) && alwaysLeaves(branch->then.get());
    }
    if (auto* attempt = dynamic_cast<const TryCatchStatement*>(statement)) {
        return alwaysLeaves(attempt->tryBody.get()) && alwaysLeaves(attempt->catchBody.get());
    }
    if (auto* match = dynamic_cast<const MatchStatement*>(statement)) {
        return alwaysLeaves(match->defaultBody.get())
            && std::all_of(match->caseBodies.begin(), match->caseBodies.end(),
                [this](const auto& body) { return alwaysLeaves(body.get()); });
    }
    return false;
}
