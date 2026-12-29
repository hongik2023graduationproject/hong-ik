#ifndef PARTICLES_H
#define PARTICLES_H

#include "syntax/token.h"
#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

using TokenList = std::vector<std::shared_ptr<Token>>;

// 가져온 파일의 내용을 읽는다. 읽을 수 없으면 nullopt
using SourceReader = std::function<std::optional<std::string>(const std::string& path)>;

// 조사를 뗄 때 보는 이름들. REPL에서는 앞 입력에서 선언한 이름이 쌓인다.
enum class VerbForm { Final, Link, Modifier };

struct KnownNames {
    // 기본형별 활용과, 호출할 때 쓰는 역색인. 빈 원형은 후보가 둘 이상이라는 뜻이다.
    using Forms = std::array<std::string, 3>;
    std::unordered_map<std::string, Forms> verbs;
    std::array<std::unordered_map<std::string, std::string>, 3> originals;

    std::unordered_set<std::string> declared;
    // 함수 이름 → 매개변수마다 받는 조사("을", "에게" …). 조사를 정하지 않은 매개변수는 빈 문자열이다.
    std::unordered_map<std::string, std::vector<std::string>> functions;
    // 클래스의 메서드 → 인자를 받는지. 메서드를 조사로 부른 문장에 바른 꼴을 알려 줄 때 쓴다.
    std::unordered_map<std::string, bool> methods;
    // 함수를 담은 변수와 매개변수. 같은 이름의 메서드보다 우선한다.
    std::unordered_set<std::string> functionVariables;

    // 논리를 돌려주는 내장 함수. 이 이름으로 끝난 문장은 '그리고'와 '또는'으로 잇는다. 다시 선언한 이름은 뺀다.
    std::unordered_set<std::string> logicalSentences;

    // 읽지 못한 가져오기 파일. 그 안의 함수가 받는 조사를 모르는 까닭을 알릴 때 쓴다.
    std::vector<std::string> unreadImports;

    KnownNames();

    // 토큰열이 선언한 이름을 모은다. readImport가 있으면 가져오는 파일이 선언한 이름도 모은다.
    void collect(const TokenList& tokens, const SourceReader& readImport = {});

private:
    void collectImports(const TokenList& tokens, const SourceReader& readImport, std::unordered_set<std::string>& seen);
    void collectDeclared(const TokenList& tokens);
};

namespace particles {

    TokenList normalizeDeclarations(const TokenList& source, TokenList* topics = nullptr);

    // 같은 조사의 두 꼴을 하나로 모은다: 를 → 을, 으로 → 로, 과 → 와. 조사가 아니면 빈 문자열
    std::string canonical(const std::string& text);

    // 낱말이 앞말과 조사로 되어 있는지: 명단을
    bool endsWithParticle(const std::string& word);

    // 오류 문장에 적는 꼴: 을 → 을/를
    std::string describe(const std::string& canonicalParticle);

    // 받는 조사를 정하지 않은 내장 함수 → 괄호로 부르는 예. 오류 문장이 그대로 보여 준다.
    const std::unordered_map<std::string, std::string>& exampleCalls();

    // 이름에 붙은 문법 낱말(끝까지, 명단에서)과 조사(명단에, 이름을)를 따로 떼고, 조사 토큰에 종류를 매긴다.
    // 떼지 않으면 어차피 파스 오류가 나는 자리만 건드리므로, 전부터 돌던 코드의 뜻은 바뀌지 않는다.
    TokenList separate(const TokenList& tokens, const KnownNames& names);

} // namespace particles

#endif // PARTICLES_H
