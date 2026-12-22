#ifndef NAME_ERROR_H
#define NAME_ERROR_H

#include "common/josa.h"
#include <string>

inline std::string unknownNameMessage(const std::string& name) {
    return withJosa("'" + name + "'", "을", "를") + " 찾을 수 없습니다. 먼저 선언했는지, 이름이 맞는지 확인하세요.";
}

inline std::string unknownParentMessage(const std::string& name) {
    return "부모 클래스 " + withJosa("'" + name + "'", "을", "를") + " 찾을 수 없습니다.";
}

inline std::string missingKeyMessage(const std::string& key) {
    return "사전에 키 " + withJosa("'" + key + "'", "이", "가") + " 없습니다.";
}

#endif // NAME_ERROR_H
