#ifndef CONNECTION_MANAGER_HEADER_GUARD
#define CONNECTION_MANAGER_HEADER_GUARD

#include <chrono>
#include <unordered_map>
#include <thread>
#include <mutex>
#include <functional>
#include <atomic>
#include <vector>

template <typename IdentifierType>
class ConnectionManager
{
public:
    using TimeoutCallback = std::function<void(const IdentifierType&)>;

    ConnectionManager(std::chrono::seconds checkInterval, std::chrono::seconds timeoutDuration, TimeoutCallback callback)
        : checkInterval(checkInterval), timeoutDuration(timeoutDuration), callback(callback), running(true)
    {
        timeoutThread = std::thread(&ConnectionManager::checkTimeouts, this);
    }

    ~ConnectionManager()
    {
        running = false;
        if (timeoutThread.joinable())
        {
            timeoutThread.join();
        }
    }

    void addConnection(const IdentifierType& id)
    {
        std::lock_guard<std::mutex> lock(mutex);
        connections[id] = std::chrono::steady_clock::now();
    }

    void removeConnection(const IdentifierType& id)
    {
        std::lock_guard<std::mutex> lock(mutex);
        connections.erase(id);
    }

    void updateActivity(const IdentifierType& id)
    {
        std::lock_guard<std::mutex> lock(mutex);
        if (connections.count(id))
        {
            connections[id] = std::chrono::steady_clock::now();
        }
    }

private:
    std::chrono::seconds checkInterval;
    std::chrono::seconds timeoutDuration;
    TimeoutCallback callback;

    std::atomic<bool> running;
    std::thread timeoutThread;
    std::mutex mutex;
    std::unordered_map<IdentifierType, std::chrono::steady_clock::time_point> connections;

    void checkTimeouts()
    {
        while (running)
        {
            std::this_thread::sleep_for(checkInterval);
            auto now = std::chrono::steady_clock::now();
            std::vector<IdentifierType> toRemove;
            {
                std::lock_guard<std::mutex> lock(mutex);
                for (const auto& [id, lastActive] : connections)
                {
                    if (now - lastActive > timeoutDuration)
                    {
                        toRemove.push_back(id);
                    }
                }
            }

            for (const auto& id : toRemove)
            {
                callback(id);
                removeConnection(id);
            }
        }
    }
};

#endif // CONNECTION_MANAGER_HEADER_GUARD