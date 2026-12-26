#include "UnixSocketServer.hpp"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

bool UnixSocketServer::setNonBlocking(int fd)
{
    const int flags = fcntl(fd, F_GETFL, 0);
    if (flags == -1) {
        return false;
    }
    return fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1;
}

UnixSocketServer::UnixSocketServer(std::string socketPath)
    : socketPath(std::move(socketPath))
{
    if (this->socketPath.empty() || this->socketPath.size() >= sizeof(sockaddr_un::sun_path)) {
        std::cerr << "Invalid Unix socket path: " << this->socketPath << std::endl;
        return;
    }

    serverFd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (serverFd == -1) {
        std::cerr << "Failed to create Unix socket: " << std::strerror(errno) << std::endl;
        return;
    }

    if (!setNonBlocking(serverFd)) {
        std::cerr << "Failed to set Unix socket non-blocking: " << std::strerror(errno) << std::endl;
        close(serverFd);
        serverFd = -1;
        return;
    }

    // Remove stale socket file left by an earlier run.
    unlink(this->socketPath.c_str());

    sockaddr_un addr{};
    addr.sun_family = AF_UNIX;
    std::strncpy(addr.sun_path, this->socketPath.c_str(), sizeof(addr.sun_path) - 1);

    if (bind(serverFd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == -1) {
        std::cerr << "Failed to bind Unix socket: " << std::strerror(errno) << std::endl;
        close(serverFd);
        serverFd = -1;
        return;
    }

    if (listen(serverFd, 1) == -1) {
        std::cerr << "Failed to listen on Unix socket: " << std::strerror(errno) << std::endl;
        close(serverFd);
        serverFd = -1;
        unlink(this->socketPath.c_str());
    }
}

UnixSocketServer::~UnixSocketServer()
{
    closeClient();
    if (serverFd != -1) {
        close(serverFd);
        serverFd = -1;
        unlink(socketPath.c_str());
    }
}

bool UnixSocketServer::isListening() const
{
    return serverFd != -1;
}

bool UnixSocketServer::hasClient() const
{
    return clientFd != -1;
}

bool UnixSocketServer::tryAcceptClient()
{
    if (serverFd == -1 || clientFd != -1) {
        return false;
    }

    const int fd = accept(serverFd, nullptr, nullptr);
    if (fd == -1) {
        if (errno != EAGAIN && errno != EWOULDBLOCK) {
            std::cerr << "Failed to accept Unix socket client: " << std::strerror(errno) << std::endl;
        }
        return false;
    }

    if (!setNonBlocking(fd)) {
        std::cerr << "Failed to set client socket non-blocking: " << std::strerror(errno) << std::endl;
        close(fd);
        return false;
    }

    clientFd = fd;
    rxBuffer.clear();
    return true;
}

std::optional<std::string> UnixSocketServer::receiveMessage()
{
    flushTx();

    // Drain already-buffered lines before touching the socket again.
    if (const auto newlinePos = rxBuffer.find('\n'); newlinePos != std::string::npos) {
        std::string message = rxBuffer.substr(0, newlinePos);
        rxBuffer.erase(0, newlinePos + 1);
        return message;
    }

    if (clientFd == -1 && !tryAcceptClient()) {
        return std::nullopt;
    }

    char chunk[1024];
    while (true) {
        const ssize_t bytesRead = recv(clientFd, chunk, sizeof(chunk), MSG_DONTWAIT);
        if (bytesRead > 0) {
            rxBuffer.append(chunk, static_cast<size_t>(bytesRead));
            if (const auto newlinePos = rxBuffer.find('\n'); newlinePos != std::string::npos) {
                std::string message = rxBuffer.substr(0, newlinePos);
                rxBuffer.erase(0, newlinePos + 1);
                return message;
            }
            continue;
        }

        if (bytesRead == -1) {
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                return std::nullopt;
            }
        }

        closeClient();
        return std::nullopt;
    }
}

bool UnixSocketServer::sendMessage(std::string_view message)
{
    if (clientFd == -1) {
        return false;
    }

    txBuffer.reserve(txBuffer.size() + message.size() + 1);
    txBuffer.append(message);
    txBuffer.push_back('\n');

    flushTx();
    return clientFd != -1;
}

void UnixSocketServer::flushTx()
{
    if (clientFd == -1 || txBuffer.empty()) {
        return;
    }

    size_t totalSent = 0;
    while (totalSent < txBuffer.size()) {
        // MSG_NOSIGNAL prevents SIGPIPE when the peer disconnects during send.
        const ssize_t sent = send(
            clientFd,
            txBuffer.data() + totalSent,
            txBuffer.size() - totalSent,
            MSG_NOSIGNAL | MSG_DONTWAIT);
        if (sent == -1) {
            if (errno == EINTR) {
                continue;
            }
            if (errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            closeClient();
            return;
        }
        totalSent += static_cast<size_t>(sent);
    }

    if (totalSent > 0) {
        txBuffer.erase(0, totalSent);
    }
}

void UnixSocketServer::closeClient()
{
    if (clientFd != -1) {
        close(clientFd);
        clientFd = -1;
    }
    rxBuffer.clear();
    txBuffer.clear();
}

const std::string& UnixSocketServer::path() const
{
    return socketPath;
}
