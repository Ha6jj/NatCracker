#include "Serializer.hpp"

enum class MyCommand : uint8_t
{
    REGISTER,
    LOGIN,
    KEEPALIVE,
    CONNECT,
    ENDPOINT_INFO,
    PING,
    PONG,
    MESSAGE,
    SERVER_SHUTDOWN
};

struct RegisterArgs
{
    std::string username;
    std::string password;
};

struct LoginArgs
{
    std::string username;
    std::string password;
    std::string localIp;
    uint16_t localPort;
};

struct KeepaliveArgs
{
    std::string username;
};

struct ConnectArgs
{
    std::string myUsername;
    std::string targetUsername;
    std::string localIp;
    uint16_t localPort;
};

struct EndpointInfoArgs
{
    std::string peerUsername;
    std::string peerPublicIp;
    uint16_t peerPublicPort;
    std::string peerLocalIp;
    uint16_t peerLocalPort;
};

struct PingArgs
{
    std::string senderId;
    uint32_t sequence;
};

struct PongArgs
{
    std::string senderId;
    uint32_t sequence;
};

struct MessageArgs
{
    std::string text;
};

struct ShutdownArgs
{
    std::string message;
};

PACKET_STRUCTURE(RegisterArgs, &RegisterArgs::username, &RegisterArgs::password)
PACKET_STRUCTURE(LoginArgs, &LoginArgs::username, &LoginArgs::password, &LoginArgs::localIp, &LoginArgs::localPort)
PACKET_STRUCTURE(KeepaliveArgs, &KeepaliveArgs::username)
PACKET_STRUCTURE(ConnectArgs, &ConnectArgs::myUsername, &ConnectArgs::targetUsername, &ConnectArgs::localIp, &ConnectArgs::localPort)
PACKET_STRUCTURE(EndpointInfoArgs, &EndpointInfoArgs::peerUsername, &EndpointInfoArgs::peerPublicIp, &EndpointInfoArgs::peerPublicPort, &EndpointInfoArgs::peerLocalIp, &EndpointInfoArgs::peerLocalPort)
PACKET_STRUCTURE(PingArgs, &PingArgs::senderId, &PingArgs::sequence)
PACKET_STRUCTURE(PongArgs, &PongArgs::senderId, &PongArgs::sequence)
PACKET_STRUCTURE(MessageArgs, &MessageArgs::text)
PACKET_STRUCTURE(ShutdownArgs, &ShutdownArgs::message)