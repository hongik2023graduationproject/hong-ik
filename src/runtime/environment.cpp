#include "runtime/environment.h"

std::shared_ptr<Object> Environment::Get(const std::string& name) {
    auto* owner = Owner(name);
    return owner ? owner->store[name] : nullptr;
}

std::shared_ptr<Object> Environment::Set(const std::string& name, std::shared_ptr<Object> object) {
    store[name] = object;
    return object;
}

void Environment::Declare(
    const std::string& name, std::shared_ptr<Object> object, const std::string& typeName, bool optional) {
    store[name]        = std::move(object);
    declarations[name] = {typeName, optional};
}

Environment* Environment::Owner(const std::string& name) {
    for (auto* scope = this; scope; scope = scope->outer.get()) {
        if (scope->store.contains(name)) {
            return scope;
        }
    }
    return nullptr;
}

std::shared_ptr<Object> Environment::Update(const std::string& name, std::shared_ptr<Object> object) {
    auto* owner = Owner(name);
    if (!owner) {
        return nullptr;
    }
    owner->store[name] = object;
    return object;
}
