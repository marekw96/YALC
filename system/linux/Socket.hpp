#pragma once

#include <cstdint>
#include <netinet/in.h>

struct ClientData{
    sockaddr_in addr;
};

struct Packet{
    ClientData sender;
    uint8_t payload[1500];
};

class Socket {
public:
    Socket(uint16_t port);
    Socket(const Socket& other) = delete;
    Socket& operator=(const Socket& other) = delete;
    ~Socket();

    bool sendBroadcast(uint8_t* payload, uint64_t size);
    bool send(const ClientData& client, uint8_t* payload, uint64_t size);
    bool hasPacket();
    Packet getPacket();

private:
    int socketFd;
    int port;

    bool hasPacketCaputed = false;
    Packet capturedPacket;
};