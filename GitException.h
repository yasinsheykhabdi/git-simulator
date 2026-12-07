#ifndef GIT_EXCEPTION_H
#define GIT_EXCEPTION_H

#include <stdexcept>
#include <string>

class GitException : public std::runtime_error {
public:
    explicit GitException(const std::string& message)
        : std::runtime_error(message) {}
};

#endif