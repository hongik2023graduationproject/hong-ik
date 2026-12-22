#ifndef ENVIRONMENT_H
#define ENVIRONMENT_H

#include "runtime/object.h"
#include <memory>
#include <string>
#include <unordered_map>

// Environment
// scope 내의 변수들을 저장하는 환경
class Environment : public std::enable_shared_from_this<Environment> {
public:
    struct Declaration {
        std::string typeName;
        bool optional = false;
    };

    // 평가기 변수 조회는 핫 패스이므로 정렬이 필요 없는 unordered_map을 사용한다.
    std::unordered_map<std::string, std::shared_ptr<Object>> store;
    std::unordered_map<std::string, Declaration> declarations; // 타입을 적어 선언한 변수만
    std::shared_ptr<Environment> outer;

    Environment() = default;
    explicit Environment(std::shared_ptr<Environment> outer) : outer(std::move(outer)) {}
    ~Environment() {
        for (auto& [name, value] : store) {
            ReleaseQueue::add(value);
        }
        ReleaseQueue::drain();
    }

    std::shared_ptr<Object> Get(const std::string& name);

    std::shared_ptr<Object> Set(const std::string& name, std::shared_ptr<Object> object);

    void Declare(const std::string& name, std::shared_ptr<Object> object, const std::string& typeName, bool optional);

    // 이름을 가진 가장 가까운 스코프. 없으면 nullptr
    Environment* Owner(const std::string& name);

    // 외부 스코프까지 탐색하여 변수를 업데이트
    std::shared_ptr<Object> Update(const std::string& name, std::shared_ptr<Object> object);
};

#endif // ENVIRONMENT_H
