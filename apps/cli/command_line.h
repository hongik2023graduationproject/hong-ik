#ifndef COMMAND_LINE_H
#define COMMAND_LINE_H

#include <string>
#include <vector>

// 명령행 인자(프로그램 이름 제외)대로 파일이나 REPL을 실행하고 종료 코드를 돌려준다.
int runCommandLine(const std::vector<std::string>& arguments);

#endif // COMMAND_LINE_H
