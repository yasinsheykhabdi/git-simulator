#include "Repository.h"
#include "GitException.h"
#include <iostream>
#include <algorithm>
#include <cctype>
#include <queue>

void Repository::applySnapshotToWorkspace(const Snapshot& targetSnap) {
    // Delete tracked files in current staging that are not in targetSnap
    for (const auto& kv : stagingArea) {
        if (!targetSnap.count(kv.first)) {
            fs.deleteFileAtRepoPath(repoRoot, kv.first);
        }
    }
    // Write all files from targetSnap into workspace
    for (const auto& kv : targetSnap) {
        fs.writeFileAtRepoPath(repoRoot, kv.first, kv.second);
    }
}

std::map<int, int> Repository::getAncestorsWithDistance(int startId) const {
    std::map<int, int> dist;
    if (startId == -1) return dist;
    std::queue<int> q;
    dist[startId] = 0;
    q.push(startId);
    while (!q.empty()) {
        int u = q.front();
        q.pop();
        for (int p : commits.at(u).parentIds) {
            if (!dist.count(p)) {
                dist[p] = dist[u] + 1;
                q.push(p);
            }
        }
    }
    return dist;
}

void Repository::listBranches() const {
    ensureInitialized();
    for (const auto& kv : branches) {
        if (!detachedHead && kv.first == currentBranch) {
            std::cout << "* " << kv.first << "\n";
        } else {
            std::cout << "  " << kv.first << "\n";
        }
    }
}

void Repository::createBranch(const std::string& branchName) {
    ensureInitialized();
    if (headCommitId == -1) {
        throw GitException("fatal: not a valid object name: no commits yet");
    }
    if (branchName.empty() || branchName.find('/') != std::string::npos ||
        std::all_of(branchName.begin(), branchName.end(), ::isdigit)) {
        throw GitException("fatal: '" + branchName + "' is not a valid branch name");
    }
    if (branches.count(branchName)) {
        throw GitException("fatal: a branch named '" + branchName + "' already exists");
    }
    branches[branchName] = headCommitId;
}

void Repository::deleteBranch(const std::string& branchName) {
    ensureInitialized();
    if (!branches.count(branchName)) {
        throw GitException("error: branch '" + branchName + "' not found");
    }
    if (!detachedHead && currentBranch == branchName) {
        throw GitException("error: Cannot delete branch '" + branchName + "' checked out");
    }
    branches.erase(branchName);
}

void Repository::checkout(const std::string& target) {
    ensureInitialized();
    if (isMerging) {
        throw GitException("error: you have unmerged files; cannot checkout during merge");
    }

    bool targetIsBranch = branches.count(target) > 0;
    int targetCommitId = -1;

    if (targetIsBranch) {
        if (!detachedHead && currentBranch == target) {
            std::cout << "Already on '" << target << "'\n";
            return;
        }
        targetCommitId = branches.at(target);
        if (targetCommitId == -1) {
            throw GitException("fatal: target branch has no commits");
        }
    } else if (!target.empty() && std::all_of(target.begin(), target.end(), ::isdigit)) {
        int id = std::stoi(target);
        if (!commits.count(id)) {
            throw GitException("error: pathspec '" + target + "' did not match any commit");
        }
        targetCommitId = id;
    } else {
        throw GitException("error: pathspec '" + target + "' did not match any branch or commit");
    }

    if (hasStagedChanges() || hasUnstagedChanges()) {
        throw GitException("error: Your local changes to the following files would be overwritten by checkout. Please commit or reset them.");
    }

    const Snapshot& targetSnap = commits.at(targetCommitId).files;
    Snapshot workSnap = fs.getSubtreeSnapshot(repoRoot);

    // Check untracked file collisions
    for (const auto& kv : workSnap) {
        if (!stagingArea.count(kv.first) && targetSnap.count(kv.first)) {
            throw GitException("error: The following untracked working tree file would be overwritten by checkout: " + kv.first);
        }
    }

    applySnapshotToWorkspace(targetSnap);
    stagingArea = targetSnap;

    if (targetIsBranch) {
        detachedHead = false;
        currentBranch = target;
        headCommitId = targetCommitId;
    } else {
        detachedHead = true;
        currentBranch.clear();
        headCommitId = targetCommitId;
    }
}

void Repository::diff(const std::string& fileName) const {
    ensureInitialized();
    std::string relPath = fs.getCurrentRelPathTo(repoRoot, fileName);
    if (!stagingArea.count(relPath)) {
        throw GitException("fatal: file '" + fileName + "' is untracked or does not exist");
    }

    const FileLines& oldLines = stagingArea.at(relPath);
    FileLines newLines;
    if (fs.fileExistsInCurrentDir(fileName)) {
        newLines = fs.readFileInCurrentDir(fileName);
    }

    size_t maxLen = std::max(oldLines.size(), newLines.size());
    for (size_t i = 0; i < maxLen; ++i) {
        bool hasOld = i < oldLines.size();
        bool hasNew = i < newLines.size();
        if (hasOld && hasNew) {
            if (oldLines[i] != newLines[i]) {
                std::cout << "Line " << (i + 1) << ":\n";
                std::cout << "- " << oldLines[i] << "\n";
                std::cout << "+ " << newLines[i] << "\n";
            }
        } else if (hasOld) {
            std::cout << "Line " << (i + 1) << ":\n";
            std::cout << "- " << oldLines[i] << "\n";
        } else if (hasNew) {
            std::cout << "Line " << (i + 1) << ":\n";
            std::cout << "+ " << newLines[i] << "\n";
        }
    }
}

void Repository::merge(const std::string& branchName) {
    ensureInitialized();
    if (isMerging) {
        throw GitException("fatal: You have not concluded your merge (MERGE_HEAD exists).");
    }
    if (detachedHead) {
        throw GitException("fatal: cannot merge in detached HEAD state");
    }
    if (!branches.count(branchName)) {
        throw GitException("merge: " + branchName + " - not something we can merge");
    }
    if (hasStagedChanges() || hasUnstagedChanges()) {
        throw GitException("error: Your local changes would be overwritten by merge. Please commit or reset them.");
    }

    int currId = headCommitId;
    int targetId = branches.at(branchName);
    if (currId == -1 || targetId == -1) {
        throw GitException("fatal: cannot merge branches without commits");
    }

    auto currAnc = getAncestorsWithDistance(currId);
    auto targetAnc = getAncestorsWithDistance(targetId);

    // 1. Already up to date
    if (currId == targetId || currAnc.count(targetId)) {
        std::cout << "Already up to date\n";
        return;
    }

    // 2. Fast-Forward
    if (targetAnc.count(currId)) {
        const Snapshot& targetSnap = commits.at(targetId).files;
        Snapshot workSnap = fs.getSubtreeSnapshot(repoRoot);
        for (const auto& kv : workSnap) {
            if (!stagingArea.count(kv.first) && targetSnap.count(kv.first)) {
                throw GitException("error: Untracked working tree file would be overwritten by merge: " + kv.first);
            }
        }
        applySnapshotToWorkspace(targetSnap);
        stagingArea = targetSnap;
        branches[currentBranch] = targetId;
        headCommitId = targetId;
        std::cout << "Fast-forward\n";
        return;
    }

    // 3. Three-Way Merge: find Lowest Common Ancestor (highest commit ID among common ancestors)
    int baseId = -1;
    for (const auto& kv : currAnc) {
        if (targetAnc.count(kv.first) && kv.first > baseId) {
            baseId = kv.first;
        }
    }

    Snapshot baseSnap = (baseId != -1) ? commits.at(baseId).files : Snapshot{};
    const Snapshot& currSnap = commits.at(currId).files;
    const Snapshot& targetSnap = commits.at(targetId).files;

    std::set<std::string> allPaths;
    for (const auto& kv : baseSnap) allPaths.insert(kv.first);
    for (const auto& kv : currSnap) allPaths.insert(kv.first);
    for (const auto& kv : targetSnap) allPaths.insert(kv.first);

    Snapshot nextStaging = currSnap;
    std::set<std::string> newConflicts;

    for (const auto& path : allPaths) {
        bool inBase = baseSnap.count(path);
        bool inCurr = currSnap.count(path);
        bool inTarget = targetSnap.count(path);

        if (inCurr == inTarget && (!inCurr || currSnap.at(path) == targetSnap.at(path))) {
            // Identical in both branches
            continue;
        }

        if (inBase && inCurr && currSnap.at(path) == baseSnap.at(path)) {
            // Unchanged in current, modified or deleted in target
            if (inTarget) {
                fs.writeFileAtRepoPath(repoRoot, path, targetSnap.at(path));
                nextStaging[path] = targetSnap.at(path);
            } else {
                fs.deleteFileAtRepoPath(repoRoot, path);
                nextStaging.erase(path);
            }
            continue;
        }

        if (inBase && inTarget && targetSnap.at(path) == baseSnap.at(path)) {
            // Unchanged in target, modified or deleted in current
            continue;
        }

        if (!inBase && (inCurr != inTarget)) {
            // Added only in one branch
            if (inTarget) {
                fs.writeFileAtRepoPath(repoRoot, path, targetSnap.at(path));
                nextStaging[path] = targetSnap.at(path);
            }
            continue;
        }

        // Modify/Delete conflict
        if (inBase && (inCurr != inTarget)) {
            std::cout << "CONFLICT (modify/delete): " << path << "\n";
            const FileLines& kept = inCurr ? currSnap.at(path) : targetSnap.at(path);
            fs.writeFileAtRepoPath(repoRoot, path, kept);
            newConflicts.insert(path);
            continue;
        }

        // Line-by-line 3-way merge
        const FileLines bLines = inBase ? baseSnap.at(path) : FileLines{};
        const FileLines& cLines = currSnap.at(path);
        const FileLines& tLines = targetSnap.at(path);

        size_t maxLen = std::max({bLines.size(), cLines.size(), tLines.size()});
        FileLines mergedLines;
        bool fileHasConflict = false;

        for (size_t i = 0; i < maxLen; ++i) {
            bool bOk = i < bLines.size();
            bool cOk = i < cLines.size();
            bool tOk = i < tLines.size();

            if (cOk == tOk && (!cOk || cLines[i] == tLines[i])) {
                if (cOk) mergedLines.push_back(cLines[i]);
            } else if (cOk == bOk && (!cOk || cLines[i] == bLines[i])) {
                if (tOk) mergedLines.push_back(tLines[i]);
            } else if (tOk == bOk && (!tOk || tLines[i] == bLines[i])) {
                if (cOk) mergedLines.push_back(cLines[i]);
            } else {
                fileHasConflict = true;
                mergedLines.push_back("<<<<<<< HEAD");
                if (cOk) mergedLines.push_back(cLines[i]);
                mergedLines.push_back("=======");
                if (tOk) mergedLines.push_back(tLines[i]);
                mergedLines.push_back(">>>>>>> " + branchName);
            }
        }

        fs.writeFileAtRepoPath(repoRoot, path, mergedLines);
        if (fileHasConflict) {
            std::cout << "CONFLICT (content): Merge conflict in " << path << "\n";
            newConflicts.insert(path);
        } else {
            nextStaging[path] = mergedLines;
        }
    }

    stagingArea = nextStaging;

    if (newConflicts.empty()) {
        Commit c;
        c.id = nextCommitId++;
        c.parentIds = {currId, targetId};
        c.message = "Merge branch '" + branchName + "' into " + currentBranch;
        c.authorName = userName;
        c.authorEmail = userEmail;
        c.timestamp = getCurrentTimestamp();
        c.files = stagingArea;

        commits[c.id] = c;
        branches[currentBranch] = c.id;
        headCommitId = c.id;
    } else {
        isMerging = true;
        mergeTargetCommitId = targetId;
        mergeSourceBranch = branchName;
        conflictedFiles = newConflicts;
        std::cout << "Automatic merge failed; fix conflicts and then commit the result.\n";
    }
}