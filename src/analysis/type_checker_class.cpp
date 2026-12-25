// TypeChecker — 클래스 등록·본문 검사·멤버 lookup (spec D5, 부록 C 실측).
#include "analysis/type_checker.h"
#include "analysis/type_checker_util.h"
#include "syntax/ast/generator.h"
#include <algorithm>

// spec D5: 이름·생성자 arity 등록 + ClassInfo(필드/메서드 시그니처) 구성 후 본문 검사.
// 생성자 미정의(constructorBody 없음) 시 부모 생성자 arity 상속 (런타임 실측 2026-06-11)
void TypeChecker::checkClassStatement(ClassStatement& cls) {
    int constructorArity = static_cast<int>(cls.constructorParams.size());
    int constructorRequired =
        static_cast<int>(std::count(cls.constructorDefaults.begin(), cls.constructorDefaults.end(), nullptr));
    auto parent = cls.parentName.empty() ? classTypes_.end() : classTypes_.find(cls.parentName);
    if (!cls.constructorBody && parent != classTypes_.end()) {
        constructorArity    = parent->second->constructorArity;
        constructorRequired = parent->second->constructorRequired;
    }
    auto classType        = std::make_shared<ClassType>(cls.name, constructorArity, constructorRequired);
    classTypes_[cls.name] = classType;
    declare(cls.name, classType);
    if (!cls.parentName.empty() && parent == classTypes_.end()) {
        warnUnknownName(cls.parentName);
    }

    ClassInfo info;
    info.name = cls.name;
    info.parentName = cls.parentName;
    info.constructorArity = constructorArity;
    for (size_t i = 0; i < cls.fieldNames.size() && i < cls.fieldTypes.size(); i++) {
        info.fields[cls.fieldNames[i]] = typeFromToken(cls.fieldTypes[i], cls.fieldOptionals[i]);
        if (!cls.fieldDefaults[i]) {
            info.fieldsWithoutDefault.insert(cls.fieldNames[i]);
        }
    }
    for (const auto& method : cls.methods) {
        if (!method) {
            continue;
        }
        std::vector<std::shared_ptr<Type>> params;
        std::vector<bool> paramHasDefault;
        std::vector<std::string> paramNames;
        for (size_t i = 0; i < method->parameters.size(); i++) {
            bool optional = i < method->parameterOptionals.size() && method->parameterOptionals[i];
            params.push_back(typeFromToken(
                i < method->parameterTypes.size() ? method->parameterTypes[i] : nullptr, optional));
            paramHasDefault.push_back(i < method->defaultValues.size()
                                      && method->defaultValues[i] != nullptr);
            paramNames.push_back(method->parameters[i] ? method->parameters[i]->name : "");
        }
        auto funcType              = std::make_shared<FunctionType>(params,
            containsYield(method->body.get()) ? makeAny()
                                              : typeFromToken(method->returnType, method->returnTypeOptional),
            paramHasDefault);
        funcType->paramNames = paramNames;
        info.methods[method->name] = funcType;
    }
    classInfos_[cls.name] = std::move(info);
    noteMembersMaybeNothing(cls);

    checkClassBody(cls);
}

namespace {

    // 생성자가 끝까지 돌면 반드시 하는 일
    struct ConstructorWork {
        std::set<std::string> filledFields;
        bool callsParent = false;
    };

    bool isNamed(const Expression* expression, const std::string& name) {
        auto* identifier = dynamic_cast<const IdentifierExpression*>(expression);
        return identifier && identifier->name == name;
    }

    void noteWork(const Statement* statement, ConstructorWork& work) {
        if (auto* assign = dynamic_cast<const MemberAssignmentStatement*>(statement)) {
            if (isNamed(assign->object.get(), "자기")) {
                work.filledFields.insert(assign->member);
            }
        } else if (auto* unpack = dynamic_cast<const UnpackStatement*>(statement)) {
            for (const auto& target : unpack->targets) {
                noteWork(target.get(), work);
            }
        } else if (auto* expression = dynamic_cast<const ExpressionStatement*>(statement)) {
            auto* call = dynamic_cast<const MethodCallExpression*>(expression->expression.get());
            work.callsParent |= call && call->method == "생성" && isNamed(call->object.get(), "부모");
        }
    }

    ConstructorWork workOf(const BlockStatement& constructor) {
        ConstructorWork work;
        for (const auto& statement : constructor.statements) {
            if (containsStatement<ReturnStatement>(statement.get())) {
                break;
            }
            noteWork(statement.get(), work);
        }
        return work;
    }

} // namespace

void TypeChecker::noteMembersMaybeNothing(const ClassStatement& cls) {
    const ClassInfo& info = classInfos_.at(cls.name);
    const auto work       = cls.constructorBody ? workOf(*cls.constructorBody) : ConstructorWork{{}, true};
    const auto ancestors  = ancestorChainOf(cls.name);

    std::set<std::string> names = info.fieldsWithoutDefault;
    if (!work.callsParent) {
        for (const auto& ancestor : ancestors) {
            if (const auto* parent = findClassInfo(ancestor)) {
                names.insert(parent->fieldsWithoutDefault.begin(), parent->fieldsWithoutDefault.end());
            }
        }
    }
    for (const auto& name : work.filledFields) {
        names.erase(name);
    }
    for (const auto& [name, type] : info.fields) {
        if (mayBeNothing(*type)) {
            names.insert(name);
        }
    }
    for (const auto& [name, method] : info.methods) {
        if (mayBeNothing(*method->ret)) {
            names.insert(name);
        }
    }

    for (const auto& name : names) {
        membersMaybeNothing_.insert(cls.name + "." + name);
        for (const auto& ancestor : ancestors) {
            membersMaybeNothing_.insert(ancestor + "." + name);
        }
    }
}

bool TypeChecker::memberMayBeNothing(const std::string& className, const std::string& member) const {
    for (const ClassInfo* info = findClassInfo(className); info; info = findClassInfo(info->parentName)) {
        if (membersMaybeNothing_.contains(info->name + "." + member)) {
            return true;
        }
        if (info->fields.contains(member) || info->methods.contains(member)) {
            return false;
        }
    }
    return false;
}

// 클래스 본문 검사 (spec D5). 시그니처는 checkClassStatement에서 이미 classInfos_에 등록됨 —
// 메서드 상호 참조가 자기. 경유로 가능 (부록 C 실측).
void TypeChecker::checkClassBody(ClassStatement& cls) {
    auto self = instanceTypeOf(cls.name);
    auto prevClass = currentClassName_;
    currentClassName_ = cls.name;

    // `부모` 키워드는 부모 InstanceType으로 — 본문에서의 TC006 오탐 방지
    std::shared_ptr<Type> parentType =
        cls.parentName.empty() ? nullptr : instanceTypeOf(cls.parentName);

    const auto declareSelf = [&] {
        declare("자기", self);
        if (parentType) {
            declare("부모", parentType);
        }
    };

    std::map<std::string, long long> declaredLines;
    for (size_t i = 0; i < cls.fieldNames.size(); i++) {
        warnRepeatedName(cls.fieldNames[i], cls.fieldTypes[i]->line, declaredLines);
    }
    checkFunctionScope([&] {
        declareSelf();
        functionDepth_++;
        for (size_t i = 0; i < cls.fieldNames.size(); i++) {
            if (!cls.fieldDefaults[i]) {
                continue;
            }
            const auto declared  = typeFromToken(cls.fieldTypes[i], cls.fieldOptionals[i]);
            const auto valueType = inferExpression(cls.fieldDefaults[i]);
            if (!declared->isAssignableFrom(*valueType)) {
                warnWrongInitialValue(*declared, cls.fieldNames[i], *valueType);
            }
        }
        functionDepth_--;
    });

    if (cls.constructorBody) {
        warnRepeatedParameters(cls.constructorParams);
        checkFunctionScope([&] {
            declareSelf();
            for (size_t i = 0; i < cls.constructorParams.size(); i++) {
                if (!cls.constructorParams[i]) {
                    continue;
                }
                declare(cls.constructorParams[i]->name,
                    typeFromToken(i < cls.constructorParamTypes.size() ? cls.constructorParamTypes[i] : nullptr,
                        cls.constructorParamOptionals[i]));
            }
            for (const auto& defaultValue : cls.constructorDefaults) {
                inferExpression(defaultValue);
            }
            functionDepth_++;
            checkFlowBody(cls.constructorBody);
            functionDepth_--;
        });
    }

    declaredLines.clear();
    for (const auto& method : cls.methods) {
        if (!method) {
            continue;
        }
        warnRepeatedName(method->name, method->line, declaredLines);
        pushScope();
        declareSelf();
        checkFunctionLike(*method, false);
        popScope();
    }

    currentClassName_ = prevClass;
}

// ---- 클래스 헬퍼 (spec D5) ----

const TypeChecker::ClassInfo* TypeChecker::findClassInfo(const std::string& className) const {
    auto it = classInfos_.find(className);
    return it == classInfos_.end() ? nullptr : &it->second;
}

std::vector<std::string> TypeChecker::ancestorChainOf(const std::string& className) const {
    std::vector<std::string> chain;
    const ClassInfo* info = findClassInfo(className);
    while (info && !info->parentName.empty()) {
        if (std::find(chain.begin(), chain.end(), info->parentName) != chain.end()) {
            break;  // 순환 상속 가드
        }
        chain.push_back(info->parentName);
        info = findClassInfo(info->parentName);
    }
    return chain;
}

std::shared_ptr<Type> TypeChecker::instanceTypeOf(const std::string& className) const {
    return makeInstance(className, ancestorChainOf(className));
}

std::shared_ptr<Type> TypeChecker::lookupField(const std::string& className,
                                               const std::string& field) const {
    for (const ClassInfo* info = findClassInfo(className); info;
         info = info->parentName.empty() ? nullptr : findClassInfo(info->parentName)) {
        auto found = info->fields.find(field);
        if (found != info->fields.end()) {
            return found->second;
        }
    }
    return nullptr;
}

std::shared_ptr<FunctionType> TypeChecker::lookupMethod(const std::string& className,
                                                        const std::string& method) const {
    for (const ClassInfo* info = findClassInfo(className); info;
         info = info->parentName.empty() ? nullptr : findClassInfo(info->parentName)) {
        auto found = info->methods.find(method);
        if (found != info->methods.end()) {
            return found->second;
        }
    }
    return nullptr;
}

void TypeChecker::warnUnknownMember(const std::string& className, const std::string& member) {
    // 조상 중에 정의를 모르는 클래스(가져온 파일 등)가 있으면 거기 있는 멤버일 수 있다.
    for (const ClassInfo* info = findClassInfo(className); info && !info->parentName.empty();) {
        info = findClassInfo(info->parentName);
        if (!info) {
            return;
        }
    }
    warn(currentLine_, "TC201", "클래스 '" + className + "'에 '" + member + "' 멤버가 없습니다.");
}
