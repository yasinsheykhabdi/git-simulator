#include "CommandParser.h"
#include "GitException.h"
#include <iostream>
#include <sstream>
#include <vector>

CommandParser::CommandParser(FileSystem& fileSystem, Repository& repository)
    : fs(fileSystem), repo(repository) {}

std::string CommandParser::trim(const std::string& str) const {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, last - first + 1);
}

void CommandParser::handleEcho(const std::string& args) {
    size_t q1 = args.find('"');
    if (q1 != 0) throw GitException("Invalid echo syntax. Expected: echo \"<TEXT>\" > <FILE>");
    size_t q2 = args.find('"', q1 + 1);
    if (q2 == std::string::npos) throw GitException("Unclosed quote in echo command.");

    std::string text = args.substr(q1 + 1, q2 - q1 - 1);
    std::string rest = trim(args.substr(q2 + 1));

    bool append = false;
    std::string fileName;
    if (rest.rfind(">>", 0) == 0) {
        append = true;
        fileName = trim(rest.substr(2));
    } else if (rest.rfind(">", 0) == 0) {
        append = false;
        fileName = trim(rest.substr(1));
    } else {
        throw GitException("Invalid redirection operator in echo.");
    }

    if (fileName.empty() || fileName.find(' ') != std::string::npos) {
        throw GitException("Invalid target file name in echo.");
    }

    if (append) fs.echoAppend(text, fileName);
    else fs.echoOverwrite(text, fileName);
}

void CommandParser::handleGit(const std::string& args) {
    if (args.empty()) throw GitException("Invalid git command.");

    // Special handling for quoted arguments in config and commit
    if (args.rfind("config ", 0) == 0) {
        std::string rest = trim(args.substr(7));
        size_t spacePos = rest.find(' ');
        if (spacePos == std::string::npos) throw GitException("Invalid git config syntax.");
        std::string key = rest.substr(0, spacePos);
        std::string valPart = trim(rest.substr(spacePos + 1));
        if (valPart.size() < 2 || valPart.front() != '"' || valPart.back() != '"') {
            throw GitException("Config value must be enclosed in double quotes.");
        }
        std::string val = valPart.substr(1, valPart.size() - 2);
        if (key == "user.name") repo.configUserName(val);
        else if (key == "user.email") repo.configUserEmail(val);
        else throw GitException("Unknown config key: " + key);
        return;
    }

    if (args.rfind("commit ", 0) == 0) {
        std::string rest = trim(args.substr(7));
        if (rest.rfind("-m", 0) != 0) throw GitException("Expected -m flag in git commit.");
        std::string msgPart = trim(rest.substr(2));
        if (msgPart.size() < 2 || msgPart.front() != '"' || msgPart.back() != '"') {
            throw GitException("Commit message must be enclosed in double quotes.");
        }
        repo.commit(msgPart.substr(1, msgPart.size() - 2));
        return;
    }

    std::stringstream ss(args);
    std::vector<std::string> tokens;
    std::string tok;
    while (ss >> tok) tokens.push_back(tok);

    if (tokens.empty()) throw GitException("Invalid git command.");
    const std::string& sub = tokens[0];

    if (sub == "init" && tokens.size() == 1) {
        repo.init();
    } else if (sub == "add" && tokens.size() == 2) {
        repo.add(tokens[1]);
    } else if (sub == "reset" && tokens.size() == 2) {
        repo.reset(tokens[1]);
    } else if (sub == "status" && tokens.size() == 1) {
        repo.status();
    } else if (sub == "log" && tokens.size() == 1) {
        repo.log();
    } else if (sub == "branch") {
        if (tokens.size() == 1) repo.listBranches();
        else if (tokens.size() == 2) repo.createBranch(tokens[1]);
        else if (tokens.size() == 3 && tokens[1] == "-d") repo.deleteBranch(tokens[2]);
        else throw GitException("Invalid git branch arguments.");
    } else if (sub == "checkout" && tokens.size() == 2) {
        repo.checkout(tokens[1]);
    } else if (sub == "diff" && tokens.size() == 2) {
        repo.diff(tokens[1]);
    } else if (sub == "merge" && tokens.size() == 2) {
        repo.merge(tokens[1]);
    } else {
        throw GitException("Unknown or invalid git command: git " + args);
    }
}

bool CommandParser::executeLine(const std::string& rawLine) {
    std::string line = trim(rawLine);
    if (line.empty()) return true;
    if (line == "exit") return false;

    size_t spacePos = line.find(' ');
    std::string cmd = (spacePos == std::string::npos) ? line : line.substr(0, spacePos);
    std::string args = (spacePos == std::string::npos) ? "" : trim(line.substr(spacePos + 1));

    if (cmd == "echo") {
        handleEcho(args);
        return true;
    }
    if (cmd == "git") {
        handleGit(args);
        return true;
    }

    std::stringstream ss(args);
    std::vector<std::string> tokens;
    std::string tok;
    while (ss >> tok) tokens.push_back(tok);

    if (cmd == "pwd" && tokens.empty()) {
        std::cout << fs.pwd() << "\n";
    } else if (cmd == "ls" && tokens.empty()) {
        for (const auto& item : fs.ls()) std::cout << item << "\n";
    } else if (cmd == "mkdir" && tokens.size() == 1) {
        fs.mkdir(tokens[0]);
    } else if (cmd == "cd" && tokens.size() == 1) {
        fs.cd(tokens[0]);
    } else if (cmd == "touch" && tokens.size() == 1) {
        fs.touch(tokens[0]);
    } else if (cmd == "cat" && tokens.size() == 1) {
        for (const auto& l : fs.cat(tokens[0])) std::cout << l << "\n";
    } else if (cmd == "rm" && tokens.size() == 1) {
        fs.rm(tokens[0]);
    } else {
        throw GitException("Unknown command or invalid arguments: " + cmd);
    }
    return true;
}