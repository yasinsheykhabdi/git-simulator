#ifndef COMMIT_H
#define COMMIT_H

#include <string>
#include <vector>
#include <map>

using FileLines = std::vector<std::string>;
using Snapshot = std::map<std::string, FileLines>;

struct Commit {
    int id;
    std::vector<int> parentIds;
    std::string message;
    std::string authorName;
    std::string authorEmail;
    std::string timestamp;
    Snapshot files;
};

#endif