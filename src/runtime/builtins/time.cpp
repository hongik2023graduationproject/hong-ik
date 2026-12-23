#include "runtime/built_in.h"
#include <array>
#include <ctime>
#include <stdexcept>

using namespace std;

namespace {
    tm localTime(time_t moment) {
        tm local{};
#ifdef _WIN32
        localtime_s(&local, &moment);
#else
        localtime_r(&moment, &local);
#endif
        return local;
    }
} // namespace

std::shared_ptr<Object> Now::function(const std::vector<std::shared_ptr<Object>>& parameters) {
    if (!parameters.empty()) {
        throw runtime_error("현재시각 함수는 인자를 받지 않습니다.");
    }
    static constexpr array<const char*, 7> kWeekdays = {
        "일요일", "월요일", "화요일", "수요일", "목요일", "금요일", "토요일"};
    const tm local = localTime(time(nullptr));

    auto now           = make_shared<HashMap>();
    now->pairs["년"]   = make_shared<Integer>(local.tm_year + 1900);
    now->pairs["월"]   = make_shared<Integer>(local.tm_mon + 1);
    now->pairs["일"]   = make_shared<Integer>(local.tm_mday);
    now->pairs["요일"] = make_shared<String>(kWeekdays[static_cast<size_t>(local.tm_wday)]);
    now->pairs["시"]   = make_shared<Integer>(local.tm_hour);
    now->pairs["분"]   = make_shared<Integer>(local.tm_min);
    now->pairs["초"]   = make_shared<Integer>(local.tm_sec);
    return now;
}
