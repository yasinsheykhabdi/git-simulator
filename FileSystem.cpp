#include "FileSystem.h"
#include "GitException.h"
#include <sstream>
#include <algorithm>

FileSystem::FileSystem() {
    root = new Node("", true, nullptr);
    currentDir = root;
}

FileSystem::~FileSystem() {
    delete root;
}

void FileSystem::validateSingleName(const std::string& name) const {
    if (name.empty() || name == "." || name == ".." || name.find('/') != std::string::npos) {
        throw GitException("Invalid file or directory name: " + name);
    }
}

std::string FileSystem::getFullPath(Node* node) const {
    if (node == root) return "/";
    std::vector<std::string> parts;
    Node* curr = node;
    while (curr != nullptr && curr != root) {
        parts.push_back(curr->name);
        curr = curr->parent;
    }
    std::string path;
    for (int i = static_cast<int>(parts.size()) - 1; i >= 0; --i) {
        path += "/" + parts[i];
    }
    return path;
}

bool FileSystem::isSubPathOf(Node* ancestor, Node* node) const {
    Node* curr = node;
    while (curr != nullptr) {
        if (curr == ancestor) return true;
        curr = curr->parent;
    }
    return false;
}

std::string FileSystem::getRelativePath(Node* base, Node* target) const {
    if (base == target) return "";
    std::vector<std::string> parts;
    Node* curr = target;
    while (curr != nullptr && curr != base) {
        parts.push_back(curr->name);
        curr = curr->parent;
    }
    std::string rel;
    for (int i = static_cast<int>(parts.size()) - 1; i >= 0; --i) {
        if (!rel.empty()) rel += "/";
        rel += parts[i];
    }
    return rel;
}

std::string FileSystem::getCurrentRelPathTo(Node* repoRoot, const std::string& fileName) const {
    validateSingleName(fileName);
    std::string dirRel = getRelativePath(repoRoot, currentDir);
    return dirRel.empty() ? fileName : (dirRel + "/" + fileName);
}

Node* FileSystem::resolvePath(const std::string& path) const {
    if (path.empty()) throw GitException("Path cannot be empty.");
    Node* curr = (path[0] == '/') ? root : currentDir;
    std::stringstream ss(path);
    std::string token;
    while (std::getline(ss, token, '/')) {
        if (token.empty() || token == ".") continue;
        if (token == "..") {
            if (curr->parent != nullptr) curr = curr->parent;
        } else {
            auto it = curr->children.find(token);
            if (it == curr->children.end()) {
                throw GitException("No such file or directory: " + path);
            }
            curr = it->second;
        }
    }
    return curr;
}

std::string FileSystem::pwd() const {
    return getFullPath(currentDir);
}

void FileSystem::mkdir(const std::string& dirName) {
    validateSingleName(dirName);
    if (currentDir->children.count(dirName)) {
        throw GitException("mkdir: cannot create directory '" + dirName + "': File or directory exists");
    }
    currentDir->children[dirName] = new Node(dirName, true, currentDir);
}

void FileSystem::cd(const std::string& path) {
    Node* target = resolvePath(path);
    if (!target->isDir) {
        throw GitException("cd: not a directory: " + path);
    }
    currentDir = target;
}

std::vector<std::string> FileSystem::ls() const {
    std::vector<std::string> names;
    for (const auto& kv : currentDir->children) {
        names.push_back(kv.first);
    }
    return names; // std::map already sorts keys in ASCII order
}

void FileSystem::touch(const std::string& fileName) {
    validateSingleName(fileName);
    auto it = currentDir->children.find(fileName);
    if (it != currentDir->children.end()) {
        if (it->second->isDir) {
            throw GitException("touch: '" + fileName + "' is a directory");
        }
        return; // Existing file remains untouched
    }
    currentDir->children[fileName] = new Node(fileName, false, currentDir);
}

void FileSystem::echoOverwrite(const std::string& text, const std::string& fileName) {
    validateSingleName(fileName);
    auto it = currentDir->children.find(fileName);
    if (it != currentDir->children.end()) {
        if (it->second->isDir) {
            throw GitException("echo: '" + fileName + "' is a directory");
        }
        it->second->lines = {text};
    } else {
        Node* file = new Node(fileName, false, currentDir);
        file->lines = {text};
        currentDir->children[fileName] = file;
    }
}

void FileSystem::echoAppend(const std::string& text, const std::string& fileName) {
    validateSingleName(fileName);
    auto it = currentDir->children.find(fileName);
    if (it != currentDir->children.end()) {
        if (it->second->isDir) {
            throw GitException("echo: '" + fileName + "' is a directory");
        }
        it->second->lines.push_back(text);
    } else {
        Node* file = new Node(fileName, false, currentDir);
        file->lines.push_back(text);
        currentDir->children[fileName] = file;
    }
}

std::vector<std::string> FileSystem::cat(const std::string& fileName) const {
    validateSingleName(fileName);
    auto it = currentDir->children.find(fileName);
    if (it == currentDir->children.end()) {
        throw GitException("cat: " + fileName + ": No such file");
    }
    if (it->second->isDir) {
        throw GitException("cat: " + fileName + ": Is a directory");
    }
    return it->second->lines;
}

void FileSystem::rm(const std::string& fileName) {
    validateSingleName(fileName);
    auto it = currentDir->children.find(fileName);
    if (it == currentDir->children.end()) {
        throw GitException("rm: cannot remove '" + fileName + "': No such file");
    }
    if (it->second->isDir) {
        throw GitException("rm: cannot remove '" + fileName + "': Is a directory");
    }
    delete it->second;
    currentDir->children.erase(it);
}

void FileSystem::collectFilesHelper(Node* node, const std::string& prefix, Snapshot& out) const {
    for (const auto& kv : node->children) {
        std::string nextPath = prefix.empty() ? kv.first : (prefix + "/" + kv.first);
        if (kv.second->isDir) {
            collectFilesHelper(kv.second, nextPath, out);
        } else {
            out[nextPath] = kv.second->lines;
        }
    }
}

Snapshot FileSystem::getSubtreeSnapshot(Node* baseDir) const {
    Snapshot snap;
    collectFilesHelper(baseDir, "", snap);
    return snap;
}

bool FileSystem::fileExistsInCurrentDir(const std::string& fileName) const {
    auto it = currentDir->children.find(fileName);
    return (it != currentDir->children.end() && !it->second->isDir);
}

std::vector<std::string> FileSystem::readFileInCurrentDir(const std::string& fileName) const {
    return cat(fileName);
}

void FileSystem::writeFileAtRepoPath(Node* repoRoot, const std::string& relPath, const FileLines& content) {
    std::stringstream ss(relPath);
    std::string part;
    std::vector<std::string> parts;
    while (std::getline(ss, part, '/')) {
        if (!part.empty()) parts.push_back(part);
    }
    Node* curr = repoRoot;
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        if (!curr->children.count(parts[i])) {
            curr->children[parts[i]] = new Node(parts[i], true, curr);
        }
        curr = curr->children[parts[i]];
    }
    const std::string& fname = parts.back();
    if (!curr->children.count(fname)) {
        curr->children[fname] = new Node(fname, false, curr);
    }
    curr->children[fname]->lines = content;
}

void FileSystem::cleanEmptyDirs(Node* node, Node* stopAt) {
    while (node != nullptr && node != stopAt && node != root && node != currentDir) {
        if (node->isDir && node->children.empty()) {
            Node* p = node->parent;
            p->children.erase(node->name);
            delete node;
            node = p;
        } else {
            break;
        }
    }
}

void FileSystem::deleteFileAtRepoPath(Node* repoRoot, const std::string& relPath) {
    std::stringstream ss(relPath);
    std::string part;
    std::vector<std::string> parts;
    while (std::getline(ss, part, '/')) {
        if (!part.empty()) parts.push_back(part);
    }
    Node* curr = repoRoot;
    for (size_t i = 0; i + 1 < parts.size(); ++i) {
        if (!curr->children.count(parts[i])) return;
        curr = curr->children[parts[i]];
    }
    auto it = curr->children.find(parts.back());
    if (it != curr->children.end() && !it->second->isDir) {
        delete it->second;
        curr->children.erase(it);
        cleanEmptyDirs(curr, repoRoot);
    }
}