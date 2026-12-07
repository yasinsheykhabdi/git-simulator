#include "Repository.h"
#include "GitException.h"
#include <iostream>
#include <ctime>
#include <iomanip>
#include <sstream>
#include <queue>
#include <algorithm>

Repository::Repository(FileSystem& fileSystem)
    : fs(fileSystem),
      initialized(false),
      repoRoot(nullptr),
      nextCommitId(1),
      detachedHead(false),
      headCommitId(-1),
      isMerging(false),
      mergeTargetCommitId(-1) {}

void Repository::ensureInitialized() const {
    if (!initialized || repoRoot == nullptr || !fs.isSubPathOf(repoRoot, fs.getCurrentDir())) {
        throw GitException("fatal: not a git repository");
    }
}

std::string Repository::getCurrentTimestamp() const {
    std::time_t now = std::time(nullptr);
    std::tm* ltm = std::localtime(&now);
    std::ostringstream oss;
    oss << std::put_time(ltm, "%Y-%m-%d %H:%M:%S");
    return oss.str();
}

Snapshot Repository::getHeadSnapshot() const {
    if (headCommitId == -1) return {};
    return commits.at(headCommitId).files;
}

bool Repository::hasStagedChanges() const {
    return stagingArea != getHeadSnapshot();
}

bool Repository::hasUnstagedChanges() const {
    Snapshot workSnap = fs.getSubtreeSnapshot(repoRoot);
    for (const auto& kv : stagingArea) {
        auto it = workSnap.find(kv.first);
        if (it == workSnap.end() || it->second != kv.second) {
            return true;
        }
    }
    return false;
}

void Repository::configUserName(const std::string& name) {
    if (name.empty()) throw GitException("User name cannot be empty.");
    userName = name;
}

void Repository::configUserEmail(const std::string& email) {
    if (email.empty()) throw GitException("User email cannot be empty.");
    userEmail = email;
}

void Repository::init() {
    if (initialized && repoRoot != nullptr && fs.isSubPathOf(repoRoot, fs.getCurrentDir())) {
        throw GitException("fatal: cannot initialize repository inside an existing git repository");
    }
    initialized = true;
    repoRoot = fs.getCurrentDir();
    commits.clear();
    nextCommitId = 1;
    branches.clear();
    branches["main"] = -1;
    currentBranch = "main";
    detachedHead = false;
    headCommitId = -1;
    stagingArea.clear();
    isMerging = false;
    mergeTargetCommitId = -1;
    conflictedFiles.clear();
}

void Repository::add(const std::string& target) {
    ensureInitialized();
    if (target == ".") {
        Node* curr = fs.getCurrentDir();
        std::string currPrefix = fs.getRelativePath(repoRoot, curr);
        Snapshot subWork = fs.getSubtreeSnapshot(curr);

        // Stage all new and modified files under current directory
        for (const auto& kv : subWork) {
            std::string fullRel = currPrefix.empty() ? kv.first : (currPrefix + "/" + kv.first);
            stagingArea[fullRel] = kv.second;
            conflictedFiles.erase(fullRel);
        }

        // Stage deletions for files under current directory removed from workspace
        std::vector<std::string> toErase;
        for (const auto& kv : stagingArea) {
            bool inScope = currPrefix.empty() ||
                           kv.first == currPrefix ||
                           kv.first.rfind(currPrefix + "/", 0) == 0;
            if (inScope) {
                std::string localRel = currPrefix.empty() ? kv.first : kv.first.substr(currPrefix.size() + 1);
                if (!subWork.count(localRel)) {
                    toErase.push_back(kv.first);
                }
            }
        }
        for (const auto& path : toErase) {
            stagingArea.erase(path);
            conflictedFiles.erase(path);
        }
        return;
    }

    std::string relPath = fs.getCurrentRelPathTo(repoRoot, target);
    if (fs.fileExistsInCurrentDir(target)) {
        stagingArea[relPath] = fs.readFileInCurrentDir(target);
        conflictedFiles.erase(relPath);
    } else if (stagingArea.count(relPath) || getHeadSnapshot().count(relPath)) {
        stagingArea.erase(relPath);
        conflictedFiles.erase(relPath);
    } else {
        throw GitException("fatal: pathspec '" + target + "' did not match any files");
    }
}

void Repository::reset(const std::string& fileName) {
    ensureInitialized();
    std::string relPath = fs.getCurrentRelPathTo(repoRoot, fileName);
    Snapshot headSnap = getHeadSnapshot();

    if (!stagingArea.count(relPath) && !headSnap.count(relPath) && !fs.fileExistsInCurrentDir(fileName)) {
        throw GitException("fatal: pathspec '" + fileName + "' did not match any files");
    }

    if (headSnap.count(relPath)) {
        stagingArea[relPath] = headSnap[relPath];
    } else {
        stagingArea.erase(relPath);
    }
}

void Repository::commit(const std::string& message) {
    ensureInitialized();
    if (userName.empty() || userEmail.empty()) {
        throw GitException("fatal: author identity unknown (configure user.name and user.email)");
    }
    if (detachedHead) {
        throw GitException("fatal: cannot commit in detached HEAD state");
    }

    if (isMerging) {
        if (!conflictedFiles.empty()) {
            throw GitException("error: Committing is not possible because you have unmerged files.");
        }
        Commit c;
        c.id = nextCommitId++;
        c.parentIds = {headCommitId, mergeTargetCommitId};
        c.message = message;
        c.authorName = userName;
        c.authorEmail = userEmail;
        c.timestamp = getCurrentTimestamp();
        c.files = stagingArea;

        commits[c.id] = c;
        branches[currentBranch] = c.id;
        headCommitId = c.id;

        isMerging = false;
        mergeTargetCommitId = -1;
        mergeSourceBranch.clear();

        std::cout << "[" << currentBranch << " " << c.id << "] " << c.message << "\n";
        return;
    }

    if (!hasStagedChanges()) {
        Snapshot workSnap = fs.getSubtreeSnapshot(repoRoot);
        if (!hasUnstagedChanges() && workSnap == stagingArea) {
            std::cout << "nothing to commit, working tree clean\n";
        } else {
            std::cout << "no changes added to commit\n";
        }
        return;
    }

    Commit c;
    c.id = nextCommitId++;
    if (headCommitId != -1) c.parentIds.push_back(headCommitId);
    c.message = message;
    c.authorName = userName;
    c.authorEmail = userEmail;
    c.timestamp = getCurrentTimestamp();
    c.files = stagingArea;

    commits[c.id] = c;
    branches[currentBranch] = c.id;
    headCommitId = c.id;

    std::cout << "[" << currentBranch << " " << c.id << "] " << c.message << "\n";
}

void Repository::status() const {
    ensureInitialized();
    if (detachedHead) {
        std::cout << "HEAD detached at " << headCommitId << "\n";
    } else {
        std::cout << "On branch " << currentBranch << "\n";
    }

    Snapshot headSnap = getHeadSnapshot();
    Snapshot workSnap = fs.getSubtreeSnapshot(repoRoot);

    std::vector<std::string> stagedLines;
    std::set<std::string> allStagedAndHead;
    for (const auto& kv : stagingArea) allStagedAndHead.insert(kv.first);
    for (const auto& kv : headSnap) allStagedAndHead.insert(kv.first);

    for (const auto& path : allStagedAndHead) {
        bool inStage = stagingArea.count(path);
        bool inHead = headSnap.count(path);
        if (inStage && !inHead) {
            stagedLines.push_back("    new file: " + path);
        } else if (!inStage && inHead) {
            stagedLines.push_back("    deleted: " + path);
        } else if (stagingArea.at(path) != headSnap.at(path)) {
            stagedLines.push_back("    modified: " + path);
        }
    }

    std::vector<std::string> unstagedLines;
    for (const auto& kv : stagingArea) {
        const std::string& path = kv.first;
        if (!workSnap.count(path)) {
            unstagedLines.push_back("    deleted: " + path);
        } else if (workSnap.at(path) != kv.second) {
            unstagedLines.push_back("    modified: " + path);
        }
    }

    std::vector<std::string> untrackedLines;
    for (const auto& kv : workSnap) {
        if (!stagingArea.count(kv.first)) {
            untrackedLines.push_back("    " + kv.first);
        }
    }

    if (stagedLines.empty() && unstagedLines.empty() && untrackedLines.empty()) {
        std::cout << "nothing to commit, working tree clean\n";
        return;
    }

    if (!stagedLines.empty()) {
        std::cout << "Staged changes:\n";
        for (const auto& l : stagedLines) std::cout << l << "\n";
    }
    if (!unstagedLines.empty()) {
        std::cout << "Modified (not staged):\n";
        for (const auto& l : unstagedLines) std::cout << l << "\n";
    }
    if (!untrackedLines.empty()) {
        std::cout << "Untracked files:\n";
        for (const auto& l : untrackedLines) std::cout << l << "\n";
    }
}

void Repository::log() const {
    ensureInitialized();
    if (headCommitId == -1) {
        throw GitException("fatal: your current branch does not have any commits yet");
    }

    std::set<int> visited;
    std::queue<int> q;
    q.push(headCommitId);
    visited.insert(headCommitId);

    while (!q.empty()) {
        int curr = q.front();
        q.pop();
        for (int p : commits.at(curr).parentIds) {
            if (!visited.count(p)) {
                visited.insert(p);
                q.push(p);
            }
        }
    }

    // Print from newest (largest ID) to oldest
    bool first = true;
    for (auto it = visited.rbegin(); it != visited.rend(); ++it) {
        if (!first) std::cout << "\n";
        first = false;
        const Commit& c = commits.at(*it);
        std::cout << "commit " << c.id << "\n";
        std::cout << "Author: " << c.authorName << " <" << c.authorEmail << ">\n";
        std::cout << "Date: " << c.timestamp << "\n\n";
        std::cout << c.message << "\n";
    }
}