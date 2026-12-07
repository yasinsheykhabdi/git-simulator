#include <iostream>
#include <string>
#include "FileSystem.h"
#include "Repository.h"
#include "CommandParser.h"
#include "GitException.h"

int main() {
    FileSystem fs;
    Repository repo(fs);
    CommandParser parser(fs, repo);

    std::string line;
    while (true) {
        std::cout << "$ ";
        if (!std::getline(std::cin, line)) break;
        try {
            if (!parser.executeLine(line)) break;
        } catch (const GitException& ex) {
            std::cout << "Error: " << ex.what() << "\n";
        } catch (const std::exception& ex) {
            std::cout << "Error: " << ex.what() << "\n";
        }
    }
    return 0;
}