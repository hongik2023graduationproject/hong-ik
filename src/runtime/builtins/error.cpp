#include "runtime/built_in.h"
#include "runtime/runtime_exception.h"

using namespace std;

shared_ptr<Object> RaiseError::function(const vector<shared_ptr<Object>>& parameters) {
    if (parameters.size() != 1) {
        throw runtime_error("오류내기 함수는 인자를 1개만 받습니다.");
    }
    auto* message = dynamic_cast<String*>(parameters[0].get());
    if (!message) {
        throw runtime_error("오류내기 함수의 인자는 문자열이어야 합니다.");
    }
    throw RaisedError(message->value);
}
