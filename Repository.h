#ifndef REPOSITORY_H
#define REPOSITORY_H

#include <string>
#include <vector>
#include <map>
#include <set>
#include "FileSystem.h"
#include "Commit.h"

class Repository {
private:
    FileSystem& fs;
    std::string userName;
    std::string userEmail;

    bool initialized;
    Node* repoRoot;

    std::map<int, Commit> commits;
    int nextCommitId;

    std::map<std::string, int> branches;
    std::string currentBranch;
    bool detachedHead;
    int headCommitId;

    Snapshot stagingArea;

    // Merge state
    bool isMerging;
    int mergeTargetCommitId;
    std::string mergeSourceBranch;
    std::set<std::string> conflictedFiles;

    void ensureInitialized() const;
    std::string getCurrentTimestamp() const;
    Snapshot getHeadSnapshot() const;
    bool hasStagedChanges() const;
    bool hasUnstagedChanges() const;
    std::map<int, int> getAncestorsWithDistance(int startId) const;
    void applySnapshotToWorkspace(const Snapshot& targetSnap);

public:
    explicit Repository(FileSystem& fileSystem);

    // Phase 1 (Morteza)
    void configUserName(const std::string& name);
    void configUserEmail(const std::string& email);
    void init();
    void add(const std::string& target);
    void reset(const std::string& fileName);
    void commit(const std::string& message);
    void status() const;
    void log() const;

    // Phase 2 (Yasin)
    void listBranches() const;
    void createBranch(const std::string& branchName);
    void deleteBranch(const std::string& branchName);
    void checkout(const std::string& target);
    void diff(const std::string& fileName) const;
    void merge(const std::string& branchName);
};

#endif