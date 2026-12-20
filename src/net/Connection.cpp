#include "net/Connection.hpp"

#include "core/Log.hpp"

#include <SFML/Network/IpAddress.hpp>

namespace bzr::net {

Connection::Connection(std::unique_ptr<sf::TcpSocket> socket) : m_socket(std::move(socket)) {
    m_socket->setBlocking(false);
}

Connection::~Connection() { close(); }

void Connection::send(sf::Packet packet) {
    if (!m_alive) return;
    if (m_queue.size() >= kMaxQueue) {
        log::warn("Connection to ", remoteAddress(), " is not draining; closing it");
        close();
        return;
    }
    m_queue.push_back(std::move(packet));
    flush();
}

void Connection::flush() {
    while (m_alive && !m_queue.empty()) {
        sf::Packet& front = m_queue.front();
        const std::size_t size = front.getDataSize();
        const sf::Socket::Status status = m_socket->send(front);
        if (status == sf::Socket::Status::Done) {
            m_bytesSent += size + 4;
            m_queue.pop_front();
        } else if (status == sf::Socket::Status::Partial || status == sf::Socket::Status::NotReady) {
            return;  // try again next flush with the same packet
        } else {
            m_alive = false;
            return;
        }
    }
}

bool Connection::receive(sf::Packet& out) {
    if (!m_alive) return false;
    const sf::Socket::Status status = m_socket->receive(out);
    switch (status) {
        case sf::Socket::Status::Done: m_bytesReceived += out.getDataSize() + 4; return true;
        case sf::Socket::Status::NotReady:
        case sf::Socket::Status::Partial: return false;
        default: m_alive = false; return false;
    }
}

void Connection::close() {
    if (m_socket) m_socket->disconnect();
    m_alive = false;
    m_queue.clear();
}

std::string Connection::remoteAddress() const {
    if (!m_socket) return "?";
    const auto addr = m_socket->getRemoteAddress();
    return addr ? addr->toString() : std::string("?");
}

}  // namespace bzr::net
