#pragma once

#include <string>
#include <vector>

int CommandCheck(const std::vector<std::string>& arguments);
int CommandDump(const std::vector<std::string>& arguments);
int CommandFuzz(const std::vector<std::string>& arguments);
int CommandTables(const std::vector<std::string>& arguments);
