#pragma once

#include <optional>
#include <string>
#include <string_view>

class UnixSocketServer {
public:
    explicit UnixSocketServer(std::string socketPath);
    UnixSocketServer(const UnixSocketServer&) = delete;
    UnixSocketServer& operator=(const UnixSocketServer&) = delete;
    ~UnixSocketServer();

    bool isListening() const;
    bool hasClient() const;
    // Non-blocking: returns true only when a new client connects.
    bool tryAcceptClient();
    // Non-blocking: returns std::nullopt when no complete line is available.
    std::optional<std::string> receiveMessage();
    // Non-blocking: queues message and flushes what fits; returns false on fatal error or missing client.
    bool sendMessage(std::string_view message);
    // Non-blocking: attempts to send pending bytes queued in txBuffer.
    void flushTx();
    void closeClient();
    const std::string& path() const;

private:
    static bool setNonBlocking(int fd);

    std::string socketPath;
    int serverFd = -1;
    int clientFd = -1;
    std::string rxBuffer;
    std::string txBuffer;
};
