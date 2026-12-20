#pragma once
// Non-blocking TCP connection with an outgoing queue.
// SFML may report Partial for non-blocking sends; the same packet must then be
// re-sent until it completes, which this class handles. The queue is bounded so
// a peer that stops reading cannot make us buffer forever.

#include <SFML/Network/Packet.hpp>
#include <SFML/Network/TcpSocket.hpp>

#include <deque>
#include <memory>
#include <string>

namespace bzr::net {

class Connection {
public:
    explicit Connection(std::unique_ptr<sf::TcpSocket> socket);
    ~Connection();
    Connection(const Connection&) = delete;
    Connection& operator=(const Connection&) = delete;

    void send(sf::Packet packet);
    // Sends as much of the queue as the socket accepts right now.
    void flush();
    // Returns true when a complete packet was received.
    bool receive(sf::Packet& out);
    void close();

    [[nodiscard]] bool alive() const { return m_alive; }
    [[nodiscard]] std::size_t queued() const { return m_queue.size(); }
    [[nodiscard]] std::string remoteAddress() const;
    [[nodiscard]] std::uint64_t bytesSent() const { return m_bytesSent; }
    [[nodiscard]] std::uint64_t bytesReceived() const { return m_bytesReceived; }
    [[nodiscard]] sf::TcpSocket& socket() { return *m_socket; }

private:
    std::unique_ptr<sf::TcpSocket> m_socket;
    std::deque<sf::Packet> m_queue;
    bool m_alive = true;
    std::uint64_t m_bytesSent = 0;
    std::uint64_t m_bytesReceived = 0;
    static constexpr std::size_t kMaxQueue = 512;
};

}  // namespace bzr::net
