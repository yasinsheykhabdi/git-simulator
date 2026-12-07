#ifndef FILE_SYSTEM_H
#define FILE_SYSTEM_H

#include <string>
#include <vector>
#include <map>
#include "Commit.h"

struct Node {
    std::string name;
    bool isDir;
    Node* parent;
    std::vector<std::string> lines;
    std::map<std::string, Node*> children;

    Node(const std::string& n, bool dir, Node* p = nullptr)
        : name(n), isDir(dir), parent(p) {}

    ~Node() {
        for (auto& kv : children) {
            delete kv.second;
        }
    }
};

class FileSystem {
private:
    Node* root;
    Node* currentDir;

    void validateSingleName(const std::string& name) const;
    Node* resolvePath(const std::string& path) const;
    void collectFilesHelper(Node* node, const std::string& prefix, Snapshot& out) const;
    void cleanEmptyDirs(Node* node, Node* stopAt);

public:
    FileSystem();
    ~FileSystem();

    Node* getCurrentDir() const { return currentDir; }
    std::string getFullPath(Node* node) const;
    std::string getRelativePath(Node* base, Node* target) const;
    std::string getCurrentRelPathTo(Node* repoRoot, const std::string& fileName) const;
    bool isSubPathOf(Node* ancestor, Node* node) const;

    // Shell commands
    std::string pwd() const;
    void mkdir(const std::string& dirName);
    void cd(const std::string& path);
    std::vector<std::string> ls() const;
    void touch(const std::string& fileName);
    void echoOverwrite(const std::string& text, const std::string& fileName);
    void echoAppend(const std::string& text, const std::string& fileName);
    std::vector<std::string> cat(const std::string& fileName) const;
    void rm(const std::string& fileName);

    // Helpers for Repository
    Snapshot getSubtreeSnapshot(Node* baseDir) const;
    bool fileExistsInCurrentDir(const std::string& fileName) const;
    std::vector<std::string> readFileInCurrentDir(const std::string& fileName) const;
    void writeFileAtRepoPath(Node* repoRoot, const std::string& relPath, const FileLines& content);
    void deleteFileAtRepoPath(Node* repoRoot, const std::string& relPath);
};

#endif