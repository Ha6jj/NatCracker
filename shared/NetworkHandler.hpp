#ifndef NETWORK_HEADER_GUARD
#define NETWORK_HEADER_GUARD

#include <cstdint>
#include <vector>
#include <string>
#include <stdexcept>
#include <system_error>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <netdb.h>
#include <errno.h>
#endif

namespace Network
{

struct Address
{
    std::string ip;
    uint16_t port;

    bool operator==(const Address& other) const
    {
        return ip == other.ip && port == other.port;
    }

    bool operator!=(const Address& other) const
    {
        return !(*this == other);
    }
};

class UDPmessage
{
public:
    Address address;
    std::vector<uint8_t> payload;

    UDPmessage(size_t buffer_size = 32) : payload(buffer_size) {}

    void resize(size_t new_size)
    {
        payload.resize(new_size);
    }
};

#ifdef _WIN32
    using SocketType = SOCKET;
    const SocketType INVALID_SOCKET_VALUE = INVALID_SOCKET;
    #define CLOSE_SOCKET(s) closesocket(s)
#else
    using SocketType = int;
    const SocketType INVALID_SOCKET_VALUE = -1;
    #define CLOSE_SOCKET(s) close(s)
#endif

class NetworkHandler
{
public:
    NetworkHandler()
    {
        #ifdef _WIN32
            WSAData wsaData;
            if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0)
            {
                throw std::runtime_error("WSAStartup failed: " + GetLastErrorString());
            }
        #endif

        socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        if (socket_ == INVALID_SOCKET_VALUE)
        {
            throw std::runtime_error("Socket creation failed: " + GetLastErrorString());
        }
    }

    ~NetworkHandler()
    {
        CLOSE_SOCKET(socket_);
        #ifdef _WIN32
            WSACleanup();
        #endif
    }

    void BindSocket(const Address& address)
    {
        sockaddr_in service = CreateAddress(address);
        if (bind(socket_, reinterpret_cast<sockaddr*>(&service), sizeof(service)) < 0)
        {
            throw std::runtime_error("Binding socket failed: " + GetLastErrorString());
        }
    }

    void sendTo(const UDPmessage& message)
    {
        sockaddr_in dest = CreateAddress(message.address);

        int err = sendto(
            socket_, 
            (char*) (message.payload.data()),
            static_cast<int>(message.payload.size()), 
            0, 
            reinterpret_cast<sockaddr*>(&dest), 
            sizeof(dest)
        );

        if (err < 0)
        {
            throw std::runtime_error("Sending failed: " + GetLastErrorString());
        }
    }

    void receiveFrom(UDPmessage* message)
    {
        if (!message || !message->payload.data())
        {
            throw std::runtime_error("Invalid message");
        }

        sockaddr_in source;
        uint32_t sourceLen = sizeof(source);

        int receivedBytes = recvfrom(
            socket_, 
            (char*) (message->payload.data()),
            static_cast<int>(message->payload.capacity()),
            0, 
            reinterpret_cast<sockaddr*>(&source), 
            &sourceLen
        );

        if (receivedBytes < 0)
        {
            throw std::runtime_error("Receiving failed: " + GetLastErrorString());
        }

        message->address = GetAddress(source);
    }

    std::string getLocalIP()
    {
        char ipBuff[128];
        if (gethostname(ipBuff, sizeof(ipBuff)) < 0)
        {
            throw std::runtime_error("gethostname failed: " + GetLastErrorString());
        }

        hostent* host = gethostbyname(ipBuff);
        if (host == nullptr)
        {
            #ifdef _WIN32
                throw std::runtime_error("gethostbyname failed: " + std::to_string(WSAGetLastError()));
            #else
                throw std::runtime_error("gethostbyname failed: " + std::string(hstrerror(h_errno)));
            #endif
        }

        char ipStr[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, reinterpret_cast<in_addr*>(host->h_addr_list[0]), ipStr, INET_ADDRSTRLEN);
        return std::string(ipStr);
    }

    NetworkHandler(const NetworkHandler&) = delete;
    NetworkHandler& operator=(const NetworkHandler&) = delete;

private:
    SocketType socket_;

    static std::string GetLastErrorString()
    {
        #ifdef _WIN32
            return std::to_string(WSAGetLastError());
        #else
            return std::to_string(errno);
        #endif
    }

    sockaddr_in CreateAddress(const Address& address)
    {
        sockaddr_in service{};
        service.sin_family = AF_INET;
        service.sin_port = htons(address.port);

        if (address.ip.empty())
        {
            service.sin_addr.s_addr = INADDR_ANY;
        }
        else
        {
            int err = inet_pton(AF_INET, address.ip.c_str(), &service.sin_addr);
            if (err != 1)
            {
                throw std::runtime_error("Invalid IP address: " + address.ip);
            }
        }
        return service;
    }

    Address GetAddress(sockaddr_in service)
    {
        Address address;
        char ipStr[INET_ADDRSTRLEN];
        inet_ntop(AF_INET, &service.sin_addr, ipStr, INET_ADDRSTRLEN);
        
        address.ip = std::string(ipStr);
        address.port = ntohs(service.sin_port);
        return address;
    }
};

} // namespace Network

#endif // NETWORK_HEADER_GUARD
