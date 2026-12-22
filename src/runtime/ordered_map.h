#ifndef ORDERED_MAP_H
#define ORDERED_MAP_H

#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

// 넣은 순서대로 도는 사전. 있던 키에 다시 넣으면 자리를 지키고 값만 바뀐다.
// 찾기와 넣기는 평균 O(1), 지우기는 뒤 항목의 자리를 당기므로 O(n)이다.
template <typename Value>
class OrderedMap {
public:
    using Entry          = std::pair<std::string, Value>;
    using const_iterator = typename std::vector<Entry>::const_iterator;

    Value& operator[](const std::string& key) {
        const auto [position, inserted] = positions_.try_emplace(key, entries_.size());
        if (inserted) {
            entries_.emplace_back(key, Value{});
        }
        return entries_[position->second].second;
    }

    const_iterator find(const std::string& key) const {
        const auto position = positions_.find(key);
        return position == positions_.end() ? entries_.end()
                                            : entries_.begin() + static_cast<std::ptrdiff_t>(position->second);
    }

    void erase(const std::string& key) {
        const auto position = positions_.find(key);
        if (position == positions_.end()) {
            return;
        }
        const size_t index = position->second;
        positions_.erase(position);
        entries_.erase(entries_.begin() + static_cast<std::ptrdiff_t>(index));
        for (size_t i = index; i < entries_.size(); i++) {
            positions_[entries_[i].first] = i;
        }
    }

    template <typename Visit>
    void forEachValue(Visit visit) {
        for (auto& [key, value] : entries_) {
            visit(value);
        }
    }

    bool contains(const std::string& key) const {
        return positions_.contains(key);
    }
    size_t size() const {
        return entries_.size();
    }
    const_iterator begin() const {
        return entries_.begin();
    }
    const_iterator end() const {
        return entries_.end();
    }

private:
    std::vector<Entry> entries_;
    std::unordered_map<std::string, size_t> positions_;
};

#endif // ORDERED_MAP_H
