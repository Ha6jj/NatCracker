#include "NetworkHandler.hpp"
#include "Commands.hpp"
#include "ConnectionManager.hpp"
#include <iostream>
#include <sstream>

class P2PClient
{
public:
    P2PClient(uint16_t localPort, const std::string& serverIp, uint16_t serverPort)
        : localPort(localPort), serverAddr{serverIp, serverPort}, running(true), loggedIn(false)
    {
        localIp = networkHandler.getLocalIP();
        networkHandler.BindSocket(Network::Address{"", localPort});
        receiverThread = std::thread(&P2PClient::receiveLoop, this);
        pingThread = std::thread(&P2PClient::pingLoop, this);
        setupCommands();
    }

    ~P2PClient()
    {
        running = false;
        if (receiverThread.joinable()) receiverThread.join();
        if (keepAliveThread.joinable()) keepAliveThread.join();
        if (pingThread.joinable()) pingThread.join();
    }

    void run()
    {
        std::string line;
        std::cout << "Commands: register, login, connect, send" << std::endl;
        while (std::getline(std::cin, line))
        {
            std::istringstream iss(line);
            std::string command;
            iss >> command;

            if (command == "register")
            {
                if (iss >> username >> password)
                {
                    RegisterArgs args{username, password};
                    sendPacket(MyCommand::REGISTER, std::move(args));
                    std::cout << "Registration request sent for " << username << std::endl;
                }
                else
                {
                    std::cout << "Usage: register username password" << std::endl;
                }
            }
            else if (command == "login")
            {
                if (loggedIn)
                {
                    std::cout << "Logged in already" << std::endl;
                    continue;
                }
                LoginArgs args{username, password, localIp, localPort};
                sendPacket(MyCommand::LOGIN, std::move(args));
                std::cout << "Login request sent" << std::endl;

                loggedIn = true;
                keepAliveThread = std::thread(&P2PClient::keepAliveLoop, this);
            }
            else if (command == "connect")
            {
                std::cout << "Connect: " << loggedIn << std::endl;
                if (!loggedIn)
                {
                    std::cout << "Log in first" << std::endl;
                    continue;
                }

                std::string targetUsername;
                if (iss >> targetUsername)
                {
                    ConnectArgs args{username, targetUsername, localIp, localPort};
                    sendPacket(MyCommand::CONNECT, std::move(args));
                    std::cout << "Connection request sent to " << targetUsername << std::endl;
                }
                else
                {
                    std::cout << "Usage: connect targetUsername" << std::endl;
                }
            }
            else if (command == "send")
            {
                std::string targetUsername, text;
                if (iss >> targetUsername)
                {
                    std::getline(iss, text);
                    if (!text.empty() && text[0] == ' ')
                    {
                        text = text.substr(1);
                    }
                    sendMessage(targetUsername, text);
                }
                else
                {
                    std::cout << "Usage: send targetUsername message" << std::endl;
                }
            }
            else
            {
                std::cout << "Unknown command. Use: register, login, connect, send" << std::endl;
            }
        }
    }

private:
    std::string localIp;
    uint16_t localPort;
    std::string username;
    std::string password;
    Network::Address serverAddr;

    std::atomic<bool> running;
    std::atomic<bool> loggedIn;
    Network::NetworkHandler networkHandler;
    CommandFactory factory;

    std::mutex mutex;
    std::thread receiverThread;
    std::thread keepAliveThread;
    std::thread pingThread;

    struct PeerInfo
    {
        Network::Address address;
    };
    std::unordered_map<std::string, PeerInfo> peers;
    std::unordered_map<std::string, std::string> addressToUsername;

    ConnectionManager<std::string> peerManager
    {
        std::chrono::seconds(5), // -> config
        std::chrono::seconds(60),
        [this](const std::string& username)
        {
            std::lock_guard<std::mutex> lock(mutex);
            std::cout << "Peer " << username << " timed out" << std::endl;
            peers.erase(username);
        }
    };

    void setupCommands()
    {
        REGISTER_COMMAND(factory, MyCommand::REGISTER, RegisterArgs);
        REGISTER_COMMAND(factory, MyCommand::LOGIN, LoginArgs);
        REGISTER_COMMAND(factory, MyCommand::KEEPALIVE, KeepaliveArgs);
        REGISTER_COMMAND(factory, MyCommand::CONNECT, ConnectArgs);
        REGISTER_COMMAND(factory, MyCommand::ENDPOINT_INFO, EndpointInfoArgs);
        REGISTER_COMMAND(factory, MyCommand::PING, PingArgs);
        REGISTER_COMMAND(factory, MyCommand::PONG, PongArgs);
        REGISTER_COMMAND(factory, MyCommand::MESSAGE, MessageArgs);
        REGISTER_COMMAND(factory, MyCommand::SERVER_SHUTDOWN, ShutdownArgs);
    }

    void keepAliveLoop()
    {
        KeepaliveArgs args{username};
        Network::UDPmessage msg;
        msg.address = serverAddr;
        msg.payload = factory.create(MyCommand::KEEPALIVE, std::move(args)).build();
        while (running)
        {
            std::this_thread::sleep_for(std::chrono::seconds(10)); // -> config
            if (loggedIn)
            {
                networkHandler.sendTo(msg);
            }
        }
    }

    void sendMessage(const std::string& targetUsername, const std::string& text)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (peers.count(targetUsername))
        {
            MessageArgs args{text};
            Network::UDPmessage msg;
            msg.address = peers[targetUsername].address;
            msg.payload = factory.create(MyCommand::MESSAGE, std::move(args)).build();
            networkHandler.sendTo(msg);
            std::cout << "Message sent to " << targetUsername << ": " << text << std::endl;
        }
        else
        {
            std::cout << "Not connected to " << targetUsername << std::endl;
        }
    }

    void receiveLoop()
    {
        Network::UDPmessage msg(1024);
        while (running)
        {
            try
            {
                networkHandler.receiveFrom(&msg); // add timeout(in receiveFrom) -> config
                handleIncomingMessage(msg);
            }
            catch (const std::exception& e)
            {
                std::cerr << "Receive error: " << e.what() << std::endl;
            }
        }
    }

    void handleIncomingMessage(const Network::UDPmessage& msg)
    {
        try
        {
            auto [command, deserializer] = factory.deserializePacket(msg.payload);
            if (msg.address == serverAddr)
            {
                if (command == MyCommand::ENDPOINT_INFO)
                {
                    auto& args = static_cast<CommandDeserializer<EndpointInfoArgs>&>(*deserializer.get()).getArgs();
                    initiateHolePunching(args);
                }
                else if (command == MyCommand::SERVER_SHUTDOWN)
                {
                    auto& args = static_cast<CommandDeserializer<ShutdownArgs>&>(*deserializer.get()).getArgs();
                    loggedIn = false;
                }
            }
            else
            {
                std::lock_guard<std::mutex> lock(mutex);
                std::string addrKey = msg.address.ip + ":" + std::to_string(msg.address.port);
                switch (command)
                {
                    case MyCommand::PING:
                    {
                        auto& args = static_cast<CommandDeserializer<PingArgs>&>(*deserializer.get()).getArgs();

                        if (!peers.count(args.senderId))
                        {
                            PeerInfo info;
                            info.address = msg.address;
                            peers[args.senderId] = info;
                            peerManager.addConnection(args.senderId);
                        }
                        else
                        {
                            peers[args.senderId].address = msg.address;
                            peerManager.updateActivity(args.senderId);
                        }
                        addressToUsername[addrKey] = args.senderId;

                        PongArgs pongArgs{username, args.sequence};
                        Network::UDPmessage response;
                        response.address = msg.address;
                        response.payload = factory.create(MyCommand::PONG, std::move(pongArgs)).build();
                        networkHandler.sendTo(response);

                        std::cout << "Connected to " << args.senderId << " at " << msg.address.ip << ":" << msg.address.port << std::endl;
                        break;
                    }
                    case MyCommand::PONG:
                    {
                        auto& args = static_cast<CommandDeserializer<PongArgs>&>(*deserializer.get()).getArgs();
                        if (peers.count(args.senderId))
                        {
                            PeerInfo& info = peers[args.senderId];
                            info.address = msg.address;
                            addressToUsername[addrKey] = args.senderId;
                            peerManager.updateActivity(args.senderId);
                            std::cout << "Connection confirmed with " << args.senderId << std::endl;
                        }
                        break;
                    }
                    case MyCommand::MESSAGE:
                    {
                        auto& args = static_cast<CommandDeserializer<MessageArgs>&>(*deserializer.get()).getArgs();
                        if (addressToUsername.count(addrKey))
                        {
                            std::string sender = addressToUsername[addrKey];
                            peerManager.updateActivity(sender);
                            std::cout << sender << ": " << args.text << std::endl;
                        }
                        break;
                    }
                }
            }
        }
        catch (const std::exception& e)
        {
            std::cerr << "Message handling error: " << e.what() << std::endl;
        }
    }

    void initiateHolePunching(const EndpointInfoArgs& peerInfo)
    {
        Network::Address publicAddr{peerInfo.peerPublicIp, peerInfo.peerPublicPort};
        Network::Address localAddr{peerInfo.peerLocalIp, peerInfo.peerLocalPort};
        PingArgs pingArgs{username, 0};
        Network::UDPmessage msg;
        msg.payload = factory.create(MyCommand::PING, std::move(pingArgs)).build();

        msg.address = publicAddr;
        networkHandler.sendTo(msg);
        msg.address = localAddr;
        networkHandler.sendTo(msg);

        std::lock_guard<std::mutex> lock(mutex);
        if (!peers.count(peerInfo.peerUsername))
        {
            PeerInfo info;
            info.address = Network::Address{"", 0};
            peers[peerInfo.peerUsername] = info;
            peerManager.addConnection(peerInfo.peerUsername);
        }
    }

    void pingLoop()
    {
        while (running)
        {
            std::this_thread::sleep_for(std::chrono::seconds(10)); // -> config
            {
                std::lock_guard<std::mutex> lock(mutex);
                for (const auto& [peerUsername, peerInfo] : peers)
                {
                    if (peerInfo.address.port != 0)
                    {
                        PingArgs pingArgs{username, 0};
                        Network::UDPmessage msg;
                        msg.address = peerInfo.address;
                        msg.payload = factory.create(MyCommand::PING, std::move(pingArgs)).build();
                        networkHandler.sendTo(msg);
                    }
                }
            }
        }
    }

    template<typename T>
    void sendPacket(MyCommand cmd, T&& args)
    {
        Network::UDPmessage msg;
        msg.address = serverAddr;
        msg.payload = factory.create(cmd, std::forward<T>(args)).build();
        networkHandler.sendTo(msg);
    }
};

int main(int argc, char* argv[])
{
    if (argc != 2)
    {
        std::cerr << "Usage: " << argv[0] << " <localPort>" << std::endl;
        return 1;
    }

    try
    {
        uint16_t localPort = std::stoi(argv[1]);
        std::string serverIp = "127.0.0.1"; // -> config
        uint16_t serverPort = 5555;
        P2PClient client(localPort, serverIp, serverPort);

        client.run();
    }
    catch (const std::exception& e)
    {
        std::cerr << "Error: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}