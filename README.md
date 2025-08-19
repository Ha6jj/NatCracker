# NatCracker (P2P NAT Traversal)
----
- UDP-based P2P messaging with central server for facilitation
- Supports user registration, login, and direct peer connections via NAT hole punching

## 🛠 Build and Launch
![C++](https://img.shields.io/badge/C++-17-blue.svg)
![CMake](https://img.shields.io/badge/CMake-3.12+-green.svg)
----
Compile the server and client using CMake or directly with g++

Set port that your server will listen (default 5555) __before compilation__
 ```bash
git clone https://github.com/Ha6jj/NatCracker.git
cd NatCracker

mkdir build
cd build

cmake ..
make
```
This will produce server and client executables in /bin directory

## 💫 Usage
- Start the server first.
- Launch clients and interact via console commands.
- Clients connect to the server (hardcoded to 127.0.0.1:5555; edit client.cpp to change).
- Enjoy using commands:

| Command      | Usage                                 | Description              |
|--------------|---------------------------------------|--------------------------|
| **register** | `register <username> <password>`      | Register a new user.     |
| **login**    | `login`                               | Log in with credentials. |
| **connect**  | `connect <target_username>`           | Connect to another user. |
| **send**     | `send <target_username> <message ..>` | Send a message to a peer.|

- Restrictions: Username and passwords can't contain spaces; must register and login before connecting or sending messages. Chats are direct P2P after connection.
