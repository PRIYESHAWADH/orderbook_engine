#pragma once

#include <string>
#include <chrono>

namespace orderbook {

/**
 * @brief WebSocket Message structure
 */
struct WebSocketMessage {
    enum class Type : uint8_t {
        TEXT = 0,
        BINARY = 1,
        PING = 2,
        PONG = 3,
        CLOSE = 4,
        SYSTEM_STATS = 5,
        ORDER_BOOK_UPDATE = 6,
        TRADE_UPDATE = 7,
        ORDER_UPDATE = 8,
        ERROR = 9
    };
    
    Type type;
    std::string data;
    uint64_t timestamp;
    std::string session_id;
    
    WebSocketMessage() : type(Type::TEXT), timestamp(0) {}
    WebSocketMessage(Type t, const std::string& d) : type(t), data(d), timestamp(0) {}
    WebSocketMessage(Type t, const std::string& d, uint64_t ts, const std::string& sid = "") 
        : type(t), data(d), timestamp(ts), session_id(sid) {}
    WebSocketMessage(WebSocketMessage&&) = default;
    WebSocketMessage(const WebSocketMessage&) = default;
    WebSocketMessage& operator=(WebSocketMessage&&) = default;
    WebSocketMessage& operator=(const WebSocketMessage&) = default;
};

} // namespace orderbook
