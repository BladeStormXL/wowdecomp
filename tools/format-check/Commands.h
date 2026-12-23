#ifndef TOOLS_FORMAT_CHECK_COMMANDS_H
#define TOOLS_FORMAT_CHECK_COMMANDS_H

#include <string>
#include <vector>

int CommandCheck(const std::vector<std::string>& arguments);
int CommandDump(const std::vector<std::string>& arguments);
int CommandFuzz(const std::vector<std::string>& arguments);

#endif
