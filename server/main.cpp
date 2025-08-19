#include "NetworkHandler.hpp"
#include "Commands.hpp"
#include "ConnectionManager.hpp"
#include <iostream>

class P2PServer
{
public:
    P2PServer(const std::string& ip, uint16_t port) : running(true)
    {
        Network::Address serverAddr{ip, port};
        networkHandler.BindSocket(serverAddr);
        setupCommands();
        std::cout << "Server running on " << ip << ":" << port << std::endl;
    }

    ~P2PServer()
    {
        sendShutdownNotification();
        running = false;
    }

    void run()
    {
        Network::UDPmessage msg(1024);
        while (running)
        {
            networkHandler.receiveFrom(&msg);
            handleMessage(msg);
        }
    }

private:
    std::atomic<bool> running;
    Network::NetworkHandler networkHandler;
    CommandFactory factory;

    std::mutex mutex;
    std::unordered_map<std::string, std::string> registeredUsers;
    struct OnlineUser
    {
        Network::Address publicAddr;
        Network::Address localAddr;
        std::chrono::steady_clock::time_point lastKeepalive;
    };
    std::unordered_map<std::string, OnlineUser> onlineUsers;

    ConnectionManager<std::string> userManager
    {
        std::chrono::seconds(5), // -> config
        std::chrono::seconds(60),
        [this](const std::string& username)
        {
            std::lock_guard<std::mutex> lock(mutex);
            std::cout << "User " << username << " timed out" << std::endl;
            onlineUsers.erase(username);
        }
    };

    void setupCommands()
    {
        REGISTER_COMMAND(factory, MyCommand::REGISTER, RegisterArgs);
        REGISTER_COMMAND(factory, MyCommand::LOGIN, LoginArgs);
        REGISTER_COMMAND(factory, MyCommand::KEEPALIVE, KeepaliveArgs);
        REGISTER_COMMAND(factory, MyCommand::CONNECT, ConnectArgs);
        REGISTER_COMMAND(factory, MyCommand::ENDPOINT_INFO, EndpointInfoArgs);
    }

    void handleMessage(const Network::UDPmessage& msg)
    {
        try
        {
            auto [command, deserializer] = factory.deserializePacket(msg.payload);
            switch (command)
            {
                case MyCommand::REGISTER:
                {
                    auto& args = static_cast<CommandDeserializer<RegisterArgs>&>(*deserializer.get()).getArgs();
                    std::lock_guard<std::mutex> lock(mutex);
                    if (registeredUsers.find(args.username) == registeredUsers.end())
                    {
                        registeredUsers[args.username] = args.password;
                        std::cout << "Registered user: " << args.username << std::endl;
                    }
                    break;
                }
                case MyCommand::LOGIN:
                {
                    auto& args = static_cast<CommandDeserializer<LoginArgs>&>(*deserializer.get()).getArgs();
                    std::lock_guard<std::mutex> lock(mutex);
                    std::string username = args.username;
                    if (registeredUsers.count(username) && registeredUsers[username] == args.password)
                    {
                        OnlineUser user;
                        user.publicAddr = msg.address;
                        user.localAddr = {args.localIp, args.localPort};
                        user.lastKeepalive = std::chrono::steady_clock::now();

                        onlineUsers[username] = user;
                        userManager.addConnection(username);

                        std::cout << "User logged in: " << username << std::endl;
                    }
                    break;
                }
                case MyCommand::KEEPALIVE:
                {
                    auto& args = static_cast<CommandDeserializer<KeepaliveArgs>&>(*deserializer.get()).getArgs();
                    std::lock_guard<std::mutex> lock(mutex);
                    std::string username = args.username;
                    if (onlineUsers.count(username))
                    {
                        OnlineUser& user = onlineUsers[username];
                        if (user.publicAddr != msg.address)
                        {
                            user.publicAddr = msg.address;
                        }
                        userManager.updateActivity(username);
                    }
                    break;
                }
                case MyCommand::CONNECT:
                {
                    auto& args = static_cast<CommandDeserializer<ConnectArgs>&>(*deserializer.get()).getArgs();
                    std::lock_guard<std::mutex> lock(mutex);
                    std::string myUsername = args.myUsername;
                    if (!onlineUsers.count(myUsername) || onlineUsers[myUsername].publicAddr != msg.address) break;

                    std::string targetUsername = args.targetUsername;
                    if (onlineUsers.count(targetUsername))
                    {
                        onlineUsers[myUsername].localAddr = {args.localIp, args.localPort};
                        sendEndpointInfo(myUsername, targetUsername, onlineUsers[targetUsername].publicAddr, onlineUsers[targetUsername].localAddr);
                        sendEndpointInfo(targetUsername, myUsername, onlineUsers[myUsername].publicAddr, onlineUsers[myUsername].localAddr);
                    }
                    break;
                }
                default:
                    break;
            }
        }
        catch (const std::exception& e)
        {
            std::cerr << "Server error: " << e.what() << "\n";
        }
    }

    void sendEndpointInfo(const std::string& toUsername, const std::string& peerUsername, const Network::Address& peerPublicAddr, const Network::Address& peerLocalAddr)
    {
        EndpointInfoArgs args{peerUsername, peerPublicAddr.ip, peerPublicAddr.port, peerLocalAddr.ip, peerLocalAddr.port};
        Packet packet = factory.create(MyCommand::ENDPOINT_INFO, std::move(args));
        Network::UDPmessage msg;
        msg.address = onlineUsers[toUsername].publicAddr;
        msg.payload = packet.build();
        networkHandler.sendTo(msg);
    }

    void sendShutdownNotification()
    {
        std::lock_guard<std::mutex> lock(mutex);
        Network::UDPmessage msg(32);
        ShutdownArgs args{"Server is shutting down"};
        msg.payload = factory.create(MyCommand::SERVER_SHUTDOWN, std::move(args)).build();
        for (const auto& user : onlineUsers)
        {
            msg.address = user.second.publicAddr;
            networkHandler.sendTo(msg);
        }
    }
};

int main()
{
    P2PServer server("", 5555);
    server.run();
    return 0;
}