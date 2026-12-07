#ifndef COMMAND_PARSER_H
#define COMMAND_PARSER_H

#include <string>
#include "FileSystem.h"
#include "Repository.h"

class CommandParser {
private:
    FileSystem& fs;
    Repository& repo;

    std::string trim(const std::string& str) const;
    void handleEcho(const std::string& args);
    void handleGit(const std::string& args);

public:
    CommandParser(FileSystem& fileSystem, Repository& repository);
    bool executeLine(const std::string& line); // returns false on 'exit'
};

#endif