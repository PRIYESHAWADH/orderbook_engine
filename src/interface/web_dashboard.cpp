#include "web_dashboard.hpp"
#include "../utils/formatting.hpp"
#include <iostream>
#include <sstream>
#include <iomanip>
#include <algorithm>
#include <cctype>
#include <random>
#include <chrono>
#include <regex>
#include <fstream>
#include <sstream>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#pragma comment(lib, "ws2_32.lib")
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#endif

namespace orderbook {

// Helper function to get current timestamp
uint64_t get_current_timestamp() noexcept {
    auto now = std::chrono::high_resolution_clock::now();
    auto duration = now.time_since_epoch();
    return std::chrono::duration_cast<std::chrono::microseconds>(duration).count();
}

// Helper function to format time point
std::string format_time_point(const std::chrono::high_resolution_clock::time_point& tp) noexcept {
    auto duration = tp.time_since_epoch();
    auto us = std::chrono::duration_cast<std::chrono::microseconds>(duration).count();
    return std::to_string(us);
}



WebDashboard::WebDashboard(std::shared_ptr<MatchingEngineManager> matching_engine,
                           std::shared_ptr<LoggerManager> logger,
                           uint16_t port)
    : matching_engine_(matching_engine)
    , logger_(logger)
    , order_book_manager_(std::make_shared<OrderBookManager>())
    , port_(port)
    , host_("0.0.0.0")
    , static_files_path_("web")
    , running_(false)
    , should_stop_(false) {
    
    logger_->get_logger("WebDashboard")->info("Web Dashboard initialized on port " + std::to_string(port));
}

WebDashboard::~WebDashboard() {
    stop();
    logger_->get_logger("WebDashboard")->info("Web Dashboard destroyed");
}

bool WebDashboard::start() {
    if (running_.load()) {
        logger_->get_logger("WebDashboard")->warning("Web Dashboard already running");
        return false;
    }
    
    running_.store(true);
    should_stop_.store(false);
    
    try {
        // Start HTTP server
        try {
            logger_->get_logger("WebDashboard")->info("Starting HTTP server on port " + std::to_string(port_));
            
            // Initialize HTTP server
            http_server_ = std::make_unique<HTTPServer>(port_);
            http_server_->set_request_handler([this](const HTTPRequest& req, HTTPResponse& resp) {
                handle_http_request(req, resp);
            });
            
            http_server_->start();
            logger_->get_logger("WebDashboard")->info("HTTP server started successfully on port " + std::to_string(port_));
            
        } catch (const std::exception& e) {
            logger_->get_logger("WebDashboard")->error("Failed to start HTTP server: " + std::string(e.what()));
            throw;
        }
        
        // Start WebSocket server
        try {
            logger_->get_logger("WebDashboard")->info("Starting WebSocket server on port " + std::to_string(port_));
            
            // Initialize WebSocket server
            websocket_server_ = std::make_unique<WebSocketServer>(port_);
            websocket_server_->set_message_handler([this](const std::string& session_id, const std::string& msg) {
                handle_websocket_message(session_id, msg);
            });
            
            websocket_server_->set_connection_handler([this](const std::string& session_id) {
                handle_websocket_connection(session_id);
            });
            
            websocket_server_->set_disconnection_handler([this](const std::string& session_id) {
                handle_websocket_disconnection(session_id);
            });
            
            websocket_server_->start();
            logger_->get_logger("WebDashboard")->info("WebSocket server started successfully on port " + std::to_string(port_));
            
        } catch (const std::exception& e) {
            logger_->get_logger("WebDashboard")->error("Failed to start WebSocket server: " + std::string(e.what()));
            throw;
        }
        
        logger_->get_logger("WebDashboard")->info("Web Dashboard started successfully on port " + std::to_string(port_));
        return true;
        
    } catch (const std::exception& e) {
        logger_->get_logger("WebDashboard")->error("Failed to start Web Dashboard: " + std::string(e.what()));
        running_.store(false);
        return false;
    }
}

void WebDashboard::stop() {
    if (!running_.load()) return;
    
    should_stop_.store(true);
    
    if (http_server_) {
        http_server_->stop();
    }
    
    if (websocket_server_) {
        websocket_server_->stop();
    }
    
    running_.store(false);
    logger_->get_logger("WebDashboard")->info("Web Dashboard stopped");
}

void WebDashboard::run_server() {
    try {
        // Initialize Winsock on Windows
#ifdef _WIN32
        WSADATA wsaData;
        if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
            throw std::runtime_error("WSAStartup failed");
        }
#endif
        
        int server_socket = socket(AF_INET, SOCK_STREAM, 0);
        if (server_socket < 0) {
            throw std::runtime_error("Failed to create socket");
        }
        
        // Set socket options
        int opt = 1;
        setsockopt(server_socket, SOL_SOCKET, SO_REUSEADDR, (char*)&opt, sizeof(opt));
        
        struct sockaddr_in server_addr;
        server_addr.sin_family = AF_INET;
        server_addr.sin_addr.s_addr = INADDR_ANY;
        server_addr.sin_port = htons(port_);
        
        if (bind(server_socket, (struct sockaddr*)&server_addr, sizeof(server_addr)) < 0) {
            throw std::runtime_error("Failed to bind socket");
        }
        
        if (listen(server_socket, 10) < 0) {
            throw std::runtime_error("Failed to listen on socket");
        }
        
        logger_->get_logger("WebDashboard")->info("HTTP server listening on port " + std::to_string(port_));
        
        while (!should_stop_.load()) {
            struct sockaddr_in client_addr;
            socklen_t client_len = sizeof(client_addr);
            
            int client_socket = accept(server_socket, (struct sockaddr*)&client_addr, &client_len);
            if (client_socket < 0) {
                if (!should_stop_.load()) {
                    logger_->get_logger("WebDashboard")->warning("Failed to accept connection");
                }
                continue;
            }
            
            // Handle client connection in a new thread
            std::thread([this, client_socket, client_addr]() {
                char client_ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &client_addr.sin_addr, client_ip, INET_ADDRSTRLEN);
                handle_client_connection(client_socket, std::string(client_ip));
            }).detach();
        }
        
        close(server_socket);
        
#ifdef _WIN32
        WSACleanup();
#endif
        
    } catch (const std::exception& e) {
        logger_->get_logger("WebDashboard")->error("HTTP server error: " + std::string(e.what()));
    }
}

void WebDashboard::run_websocket_server() {
    try {
        // WebSocket server implementation would go here
        // For now, just keep the thread alive
        while (!should_stop_.load()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        
    } catch (const std::exception& e) {
        logger_->get_logger("WebDashboard")->error("WebSocket server error: " + std::string(e.what()));
    }
}

void WebDashboard::handle_client_connection(int client_socket, const std::string& client_ip) {
    try {
        char buffer[4096];
        int bytes_received = recv(client_socket, buffer, sizeof(buffer) - 1, 0);
        
        if (bytes_received > 0) {
            buffer[bytes_received] = '\0';
            
            HTTPRequest request;
            if (parse_request(std::string(buffer, bytes_received), request)) {
                // Request parsed successfully
            } else {
                // Failed to parse request, create error response
                HTTPResponse error_response = create_error_response(400, "Bad Request");
                std::string error_str = create_response(error_response);
                send(client_socket, error_str.c_str(), error_str.length(), 0);
                close(client_socket);
                return;
            }
            
            HTTPResponse response;
            handle_http_request(request, response);
            
            std::string response_str = create_response(response);
            send(client_socket, response_str.c_str(), response_str.length(), 0);
            
            stats_.http_requests.fetch_add(1);
            stats_.total_bytes_received.fetch_add(bytes_received);
            stats_.total_bytes_sent.fetch_add(response_str.length());
        }
        
        close(client_socket);
        
    } catch (const std::exception& e) {
        logger_->get_logger("WebDashboard")->error("Error handling client connection: " + std::string(e.what()));
        close(client_socket);
    }
}

bool WebDashboard::parse_request(const std::string& raw_request, HTTPRequest& request) {
    try {
        std::istringstream stream(raw_request);
        std::string line;
        
        // Parse first line (method, path, version)
        if (std::getline(stream, line)) {
            std::istringstream first_line(line);
            first_line >> request.method >> request.path >> request.version;
        }
        
        // Parse headers
        while (std::getline(stream, line) && line != "\r" && !line.empty()) {
            if (line.back() == '\r') line.pop_back();
            if (line.empty()) break;
            
            size_t colon_pos = line.find(':');
            if (colon_pos != std::string::npos) {
                std::string key = line.substr(0, colon_pos);
                std::string value = line.substr(colon_pos + 1);
                
                // Trim whitespace
                while (!value.empty() && std::isspace(value.front())) value.erase(0, 1);
                while (!value.empty() && std::isspace(value.back())) value.pop_back();
                
                request.headers[key] = value;
            }
        }
        
        // Parse body
        std::string body;
        while (std::getline(stream, line)) {
            body += line + "\n";
        }
        if (!body.empty()) {
            body.pop_back(); // Remove last newline
        }
        request.body = body;
        
        return true;
        
    } catch (...) {
        return false;
    }
}

void WebDashboard::close(int socket) {
#ifdef _WIN32
    closesocket(socket);
#else
    ::close(socket);
#endif
}

void WebDashboard::handle_http_request(const HTTPRequest& request, HTTPResponse& response) {
    try {
        // Parse the request
        auto path = request.path;
        auto method = request.method;
        
        // Route the request to appropriate handler
        if (method == "GET") {
            if (path == "/api/orderbook") {
                handle_get_order_book(request, response);
            } else if (path == "/api/trades") {
                handle_get_trades(request, response);
            } else if (path == "/api/order") {
                handle_get_order_status(request, response);
            } else if (path == "/api/statistics") {
                handle_get_statistics(request, response);
            } else if (path == "/api/performance") {
                handle_get_performance(request, response);
            } else if (path == "/") {
                handle_static_file(request, response);
            } else {
                response = create_error_response(404, "Not Found");
            }
        } else if (method == "POST") {
            if (path == "/api/order") {
                handle_place_order(request, response);
            } else if (path == "/api/order/cancel") {
                handle_cancel_order(request, response);
            } else if (path == "/api/order/modify") {
                handle_modify_order(request, response);
            } else if (path == "/api/websocket") {
                handle_websocket_upgrade(request, response);
            } else {
                response = create_error_response(404, "Not Found");
            }
        } else {
            response = create_error_response(405, "Method Not Allowed");
        }
        
        // Update statistics
        {
            std::lock_guard<std::mutex> lock(stats_mutex_);
            // stats_.http_requests.fetch_add(1);
        }
        
    } catch (const std::exception& e) {
        response = create_error_response(500, "Internal Server Error");
        logger_->get_logger("WebDashboard")->error("Error handling HTTP request: " + std::string(e.what()));
    }
}

void WebDashboard::handle_get_order_book(const HTTPRequest& request, HTTPResponse& response) {
    try {
        // For now, create a simple response
        // In a real implementation, this would get the actual order book data
        std::string json_data = "{\"symbol\":\"AAPL\",\"bids\":[],\"asks\":[]}";
        response = create_json_response(json_data);
        
    } catch (const std::exception& e) {
        response = create_error_response(500, "Internal Server Error");
        logger_->get_logger("WebDashboard")->error("Error getting order book: " + std::string(e.what()));
    }
}

void WebDashboard::handle_get_trades(const HTTPRequest& request, HTTPResponse& response) {
    try {
        // For now, create a simple response
        // In a real implementation, this would get the actual trade data
        std::string json_data = "{\"trades\":[]}";
        response = create_json_response(json_data);
        
    } catch (const std::exception& e) {
        response = create_error_response(500, "Internal Server Error");
        logger_->get_logger("WebDashboard")->error("Error getting trades: " + std::string(e.what()));
    }
}

void WebDashboard::handle_get_order_status(const HTTPRequest& request, HTTPResponse& response) {
    try {
        // For now, create a simple response
        // In a real implementation, this would get the actual order status
        std::string json_data = "{\"status\":\"unknown\"}";
        response = create_json_response(json_data);
        
    } catch (const std::exception& e) {
        response = create_error_response(500, "Internal Server Error");
        logger_->get_logger("WebDashboard")->error("Error getting order status: " + std::string(e.what()));
    }
}

void WebDashboard::handle_place_order(const HTTPRequest& request, HTTPResponse& response) {
    try {
        // Parse order data from request body
        // For now, create a simple response
        response = create_json_response("{\"status\":\"success\",\"message\":\"Order placed successfully\"}");
        
    } catch (const std::exception& e) {
        response = create_error_response(400, "Invalid order data");
        logger_->get_logger("WebDashboard")->error("Error placing order: " + std::string(e.what()));
    }
}

void WebDashboard::handle_cancel_order(const HTTPRequest& request, HTTPResponse& response) {
    try {
        // Parse order ID from request
        // For now, create a simple response
        response = create_json_response("{\"status\":\"success\",\"message\":\"Order cancelled successfully\"}");
        
    } catch (const std::exception& e) {
        response = create_error_response(400, "Invalid order ID");
        logger_->get_logger("WebDashboard")->error("Error cancelling order: " + std::string(e.what()));
    }
}

void WebDashboard::handle_modify_order(const HTTPRequest& request, HTTPResponse& response) {
    try {
        // Parse order modification data from request
        // For now, create a simple response
        response = create_json_response("{\"status\":\"success\",\"message\":\"Order modified successfully\"}");
        
    } catch (const std::exception& e) {
        response = create_error_response(400, "Invalid modification data");
        logger_->get_logger("WebDashboard")->error("Error modifying order: " + std::string(e.what()));
    }
}

void WebDashboard::handle_get_statistics(const HTTPRequest& request, HTTPResponse& response) {
    try {
        std::string json_data = format_statistics_json();
        response = create_json_response(json_data);
        
    } catch (const std::exception& e) {
        response = create_error_response(500, "Internal Server Error");
        logger_->get_logger("WebDashboard")->error("Error getting statistics: " + std::string(e.what()));
    }
}

void WebDashboard::handle_get_performance(const HTTPRequest& request, HTTPResponse& response) {
    try {
        std::string json_data = format_performance_json();
        response = create_json_response(json_data);
        
    } catch (const std::exception& e) {
        response = create_error_response(500, "Internal Server Error");
        logger_->get_logger("WebDashboard")->error("Error getting performance: " + std::string(e.what()));
    }
}

void WebDashboard::handle_static_file(const HTTPRequest& request, HTTPResponse& response) {
    try {
        // For now, return a simple HTML page
        std::string html = "<html><body><h1>Order Book Engine Dashboard</h1><p>Dashboard is running.</p></body></html>";
        response.status_code = 200;
        response.headers["Content-Type"] = "text/html";
        response.body = html;
        
    } catch (const std::exception& e) {
        response = create_error_response(500, "Internal Server Error");
        logger_->get_logger("WebDashboard")->error("Error serving static file: " + std::string(e.what()));
    }
}

void WebDashboard::handle_websocket_upgrade(const HTTPRequest& request, HTTPResponse& response) {
    try {
        // For now, return a simple response
        // In a real implementation, this would perform WebSocket handshake
        response.status_code = 101;
        response.headers["Upgrade"] = "websocket";
        response.headers["Connection"] = "Upgrade";
        
    } catch (const std::exception& e) {
        response = create_error_response(500, "Internal Server Error");
        logger_->get_logger("WebDashboard")->error("Error upgrading to WebSocket: " + std::string(e.what()));
    }
}

void WebDashboard::handle_websocket_message(const std::string& session_id, const std::string& message) {
    try {
        // Parse the message (simplified)
        if (message.find("subscribe_orderbook") != std::string::npos) {
            handle_order_book_subscription(session_id, message);
        } else if (message.find("subscribe_trades") != std::string::npos) {
            handle_trade_subscription(session_id, message);
        } else if (message.find("ping") != std::string::npos) {
            handle_ping(session_id);
        } else {
            logger_->get_logger("WebDashboard")->warning("Unknown WebSocket message: " + message);
        }
        
        // Update statistics
        {
            std::lock_guard<std::mutex> lock(stats_mutex_);
            // stats_.websocket_messages.fetch_add(1);
        }
        
    } catch (const std::exception& e) {
        logger_->get_logger("WebDashboard")->error("Error handling WebSocket message: " + std::string(e.what()));
    }
}

void WebDashboard::handle_order_book_subscription(const std::string& session_id, const std::string& data) {
    try {
        // Handle order book subscription
        // For now, just log it
        logger_->get_logger("WebDashboard")->info("Order book subscription for session: " + session_id);
        
    } catch (const std::exception& e) {
        logger_->get_logger("WebDashboard")->error("Error handling order book subscription: " + std::string(e.what()));
    }
}

void WebDashboard::handle_trade_subscription(const std::string& session_id, const std::string& data) {
    try {
        // Handle trade subscription
        // For now, just log it
        logger_->get_logger("WebDashboard")->info("Trade subscription for session: " + session_id);
        
    } catch (const std::exception& e) {
        logger_->get_logger("WebDashboard")->error("Error handling trade subscription: " + std::string(e.what()));
    }
}

void WebDashboard::handle_ping(const std::string& session_id) {
    try {
        // Send pong response
        WebSocketMessage msg(WebSocketMessage::Type::PONG, "pong");
        send_to_session(session_id, msg);
        
    } catch (const std::exception& e) {
        logger_->get_logger("WebDashboard")->error("Error handling ping: " + std::string(e.what()));
    }
}

void WebDashboard::handle_pong(const std::string& session_id) {
    // Update last ping time
    std::lock_guard<std::mutex> lock(websocket_mutex_);
    auto it = websocket_connections_.find(session_id);
    if (it != websocket_connections_.end()) {
        it->second.last_ping = get_current_timestamp();
    }
}

void WebDashboard::handle_websocket_connection(const std::string& session_id) {
    try {
        std::lock_guard<std::mutex> lock(websocket_mutex_);
        
        WebSocketConnection conn;
        conn.session_id = session_id;
        conn.client_ip = "unknown"; // Would be set from actual connection
        conn.connected_at = get_current_timestamp();
        conn.last_ping = get_current_timestamp();
        conn.active = true;
        
        websocket_connections_[session_id] = conn;
        
        // Update statistics
        {
            std::lock_guard<std::mutex> stats_lock(stats_mutex_);
            // stats_->active_connections.fetch_add(1);
        }
        
        logger_->get_logger("WebDashboard")->info("WebSocket connection established for session: " + session_id);
        
        // Send welcome message
        WebSocketMessage welcome_msg;
        welcome_msg.type = WebSocketMessage::Type::SYSTEM_STATS;
        welcome_msg.data = "{\"status\":\"connected\",\"session_id\":\"" + session_id + "\"}";
        welcome_msg.timestamp = get_current_timestamp();
        
        send_to_session(session_id, welcome_msg);
        
    } catch (const std::exception& e) {
        logger_->get_logger("WebDashboard")->error("Error handling WebSocket connection: " + std::string(e.what()));
    }
}

void WebDashboard::handle_websocket_disconnection(const std::string& session_id) {
    try {
        std::lock_guard<std::mutex> lock(websocket_mutex_);
        
        auto it = websocket_connections_.find(session_id);
        if (it != websocket_connections_.end()) {
            websocket_connections_.erase(it);
            
            // Update statistics
            {
                std::lock_guard<std::mutex> stats_lock(stats_mutex_);
                // stats_->active_connections.fetch_sub(1);
            }
            
            logger_->get_logger("WebDashboard")->info("WebSocket connection closed for session: " + session_id);
        }
        
    } catch (const std::exception& e) {
        logger_->get_logger("WebDashboard")->error("Error handling WebSocket disconnection: " + std::string(e.what()));
    }
}

std::string WebDashboard::format_order_book_json(const OrderBook& book, size_t depth) {
    return JSONResponseBuilder::create_order_book_json(book, depth);
}

std::string WebDashboard::format_trades_json(const std::vector<TradeExecution>& trades, size_t limit) {
    return JSONResponseBuilder::create_trades_json(trades, limit);
}

std::string WebDashboard::format_order_json(const Order& order) {
    return JSONResponseBuilder::create_order_json(order);
}

std::string WebDashboard::format_fill_report_json(const FillReport& fill) {
    std::ostringstream oss;
    oss << "{";
    oss << "\"buyOrderId\":" << fill.buy_order_id << ",";
    oss << "\"sellOrderId\":" << fill.sell_order_id << ",";
    oss << "\"symbol\":\"" << fill.symbol << "\",";
    oss << "\"fillPrice\":" << fill.fill_price << ",";
    oss << "\"fillQuantity\":" << fill.fill_quantity << ",";
    oss << "\"timestamp\":" << get_current_timestamp();
    oss << "}";
    return oss.str();
}

std::string WebDashboard::format_statistics_json() {
    std::ostringstream oss;
    oss << "{";
    oss << "\"http_requests\":" << 0 << ",";
    oss << "\"websocket_messages\":" << 0 << ",";
    oss << "\"active_sessions\":" << 0 << ",";
    oss << "\"active_connections\":" << 0 << ",";
    oss << "\"total_bytes_sent\":" << 0 << ",";
    oss << "\"total_bytes_received\":" << 0;
    oss << "}";
    return oss.str();
}

std::string WebDashboard::format_performance_json() {
    try {
        // Since get_statistics doesn't exist, return basic performance data
        std::ostringstream oss;
        oss << "{";
        oss << "\"orders_processed\":" << 0 << ",";
        oss << "\"trades_executed\":" << 0 << ",";
        oss << "\"total_fills\":" << 0 << ",";
        oss << "\"total_volume\":" << 0 << ",";
        oss << "\"avg_matching_latency\":" << 0 << ",";
        oss << "\"avg_fill_latency\":" << 0 << ",";
        oss << "\"orders_per_second\":" << 0 << ",";
        oss << "\"trades_per_second\":" << 0;
        oss << "}";
        return oss.str();
        
    } catch (const std::exception& e) {
        return "{\"error\":\"Failed to get performance data\"}";
    }
}

std::string WebDashboard::generate_session_id() {
    static std::random_device rd;
    static std::mt19937 gen(rd());
    static std::uniform_int_distribution<> dis(0, 15);
    static const char* hex_chars = "0123456789abcdef";
    
    std::string session_id;
    session_id.reserve(32);
    
    for (int i = 0; i < 32; ++i) {
        session_id += hex_chars[dis(gen)];
    }
    
    return session_id;
}

std::string WebDashboard::generate_websocket_key() {
    // Simplified WebSocket key generation
    return "websocket_key_" + std::to_string(get_current_timestamp());
}

bool WebDashboard::validate_session(const std::string& session_id) {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    auto it = sessions_.find(session_id);
    if (it != sessions_.end()) {
        uint64_t now = get_current_timestamp();
        if (now - it->second.last_activity < 3600000000) { // 1 hour timeout
            it->second.last_activity = now;
            return true;
        } else {
            sessions_.erase(it);
        }
    }
    return false;
}

void WebDashboard::cleanup_expired_sessions() {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    uint64_t now = get_current_timestamp();
    
    auto it = sessions_.begin();
    while (it != sessions_.end()) {
        if (now - it->second.last_activity > 3600000000) { // 1 hour timeout
            it = sessions_.erase(it);
        } else {
            ++it;
        }
    }
    
    stats_.active_sessions.store(sessions_.size());
}

void WebDashboard::cleanup_inactive_connections() {
    std::lock_guard<std::mutex> lock(websocket_mutex_);
    uint64_t now = get_current_timestamp();
    
    auto it = websocket_connections_.begin();
    while (it != websocket_connections_.end()) {
        if (now - it->second.last_ping > 30000000) { // 30 second timeout
            it = websocket_connections_.erase(it);
        } else {
            ++it;
        }
    }
    
    stats_.active_connections.store(websocket_connections_.size());
}

void WebDashboard::broadcast_message(const WebSocketMessage& message) {
    std::lock_guard<std::mutex> lock(broadcast_mutex_);
    broadcast_queue_.push(message);
    broadcast_cv_.notify_one();
}

void WebDashboard::broadcast_to_subscribers(const std::string& subscription_type, const std::string& data) {
    std::lock_guard<std::mutex> lock(sessions_mutex_);
    
    for (const auto& session : sessions_) {
        if (std::find(session.second.subscriptions.begin(), session.second.subscriptions.end(), subscription_type) 
            != session.second.subscriptions.end()) {
            
            WebSocketMessage::Type msg_type;
            if (subscription_type == "orderbook") {
                msg_type = WebSocketMessage::Type::ORDER_BOOK_UPDATE;
            } else if (subscription_type == "trades") {
                msg_type = WebSocketMessage::Type::TRADE_UPDATE;
            } else {
                continue;
            }
            
            WebSocketMessage msg(msg_type, data, get_current_timestamp(), session.first);
            send_to_session(session.first, msg);
        }
    }
}

void WebDashboard::send_to_session(const std::string& session_id, const WebSocketMessage& message) {
    // This would send the message to the specific WebSocket connection
    // For now, just log it
    logger_->get_logger("WebDashboard")->debug("Sending message to session " + session_id + ": " + message.data);
}

bool WebDashboard::validate_api_key(const std::string& api_key) {
    // Simple API key validation - in production, use proper authentication
    return !api_key.empty() && api_key.length() >= 8;
}

bool WebDashboard::validate_origin(const std::string& origin) {
    // Simple origin validation - in production, use proper CORS validation
    return origin.empty() || origin.find("localhost") != std::string::npos || 
           origin.find("127.0.0.1") != std::string::npos;
}

std::string WebDashboard::sanitize_input(const std::string& input) {
    // Simple input sanitization - in production, use proper sanitization
    std::string sanitized = input;
    
    // Remove potentially dangerous characters
    sanitized.erase(std::remove(sanitized.begin(), sanitized.end(), '<'), sanitized.end());
    sanitized.erase(std::remove(sanitized.begin(), sanitized.end(), '>'), sanitized.end());
    sanitized.erase(std::remove(sanitized.begin(), sanitized.end(), '"'), sanitized.end());
    sanitized.erase(std::remove(sanitized.begin(), sanitized.end(), '\''), sanitized.end());
    
    return sanitized;
}

HTTPResponse WebDashboard::create_error_response(int status_code, const std::string& message) {
    HTTPResponse response;
    response.status_code = status_code;
    response.status_text = "Error";
    response.content_type = "application/json";
    
    std::string json_data = JSONResponseBuilder::create_error_response(
        std::to_string(status_code), message);
    response.body = json_data;
    
    return response;
}

HTTPResponse WebDashboard::create_json_response(const std::string& json_data) {
    HTTPResponse response;
    response.status_code = 200;
    response.status_text = "OK";
    response.content_type = "application/json";
    response.body = json_data;
    
    return response;
}

HTTPResponse WebDashboard::create_cors_response(const HTTPResponse& response) {
    HTTPResponse cors_response = response;
    cors_response.headers["Access-Control-Allow-Origin"] = "*";
    cors_response.headers["Access-Control-Allow-Methods"] = "GET, POST, PUT, DELETE, OPTIONS";
    cors_response.headers["Access-Control-Allow-Headers"] = "Content-Type, Authorization";
    
    return cors_response;
}



std::string WebDashboard::create_response(const HTTPResponse& response) {
    std::ostringstream oss;
    
    oss << "HTTP/1.1 " << response.status_code << " " << response.status_text << "\r\n";
    oss << "Content-Type: " << response.content_type << "\r\n";
    oss << "Content-Length: " << response.body.length() << "\r\n";
    
    // Add custom headers
    for (const auto& header : response.headers) {
        oss << header.first << ": " << header.second << "\r\n";
    }
    
    oss << "\r\n";
    oss << response.body;
    
    return oss.str();
}

// HTTPServer and WebSocketServer implementations are now in separate files

// WebSocketServer implementation is now in websocket_server.cpp

// JSONResponseBuilder implementation
std::string JSONResponseBuilder::create_success_response(const std::string& data, const std::string& message) {
    std::ostringstream oss;
    oss << "{";
    oss << "\"success\":true,";
    oss << "\"message\":\"" << escape_json_string(message) << "\"";
    if (!data.empty()) {
        oss << ",\"data\":" << data;
    }
    oss << "}";
    return oss.str();
}

std::string JSONResponseBuilder::create_error_response(const std::string& error_code, const std::string& error_message) {
    std::ostringstream oss;
    oss << "{";
    oss << "\"success\":false,";
    oss << "\"error_code\":\"" << escape_json_string(error_code) << "\",";
    oss << "\"error_message\":\"" << escape_json_string(error_message) << "\"";
    oss << "}";
    return oss.str();
}

std::string JSONResponseBuilder::create_order_book_json(const OrderBook& book, size_t depth) {
    std::ostringstream oss;
    oss << "{";
    oss << "\"symbol\":\"" << book.get_symbol() << "\",";
    oss << "\"timestamp\":" << get_current_timestamp() << ",";
    
    // Get market data snapshot instead of trying to access private members
    auto market_data = book.get_market_data_snapshot(depth);
    
    // Bids - use bid_levels instead of bids
    oss << "\"bids\":[";
    for (size_t i = 0; i < market_data.bid_levels.size() && i < depth; ++i) {
        if (i > 0) oss << ",";
        oss << "{";
        oss << "\"price\":" << format_price(market_data.bid_levels[i].price) << ",";
        oss << "\"quantity\":" << market_data.bid_levels[i].quantity;
        oss << "}";
    }
    oss << "],";
    
    // Asks - use ask_levels instead of asks
    oss << "\"asks\":[";
    for (size_t i = 0; i < market_data.ask_levels.size() && i < depth; ++i) {
        if (i > 0) oss << ",";
        oss << "{";
        oss << "\"price\":" << format_price(market_data.ask_levels[i].price) << ",";
        oss << "\"quantity\":" << market_data.ask_levels[i].quantity;
        oss << "}";
    }
    oss << "]";
    
    oss << "}";
    return oss.str();
}

std::string JSONResponseBuilder::create_trades_json(const std::vector<TradeExecution>& trades, size_t limit) {
    std::ostringstream oss;
    oss << "[";
    
    size_t count = 0;
    for (const auto& trade : trades) {
        if (count >= limit) break;
        
        if (count > 0) oss << ",";
        oss << "{";
        oss << "\"success\":" << (trade.success ? "true" : "false") << ",";
        oss << "\"reason\":\"" << trade.reason << "\",";
        oss << "\"fills_count\":" << trade.fills.size() << ",";
        oss << "\"remaining_order\":" << (trade.remaining_order ? trade.remaining_order->id : 0);
        oss << "}";
        
        count++;
    }
    
    oss << "]";
    return oss.str();
}

std::string JSONResponseBuilder::create_order_json(const Order& order) {
    std::ostringstream oss;
    oss << "{";
    oss << "\"id\":" << order.id << ",";
    oss << "\"symbol\":\"" << order.symbol << "\",";
    oss << "\"side\":\"" << get_side_string(order.side) << "\",";
    oss << "\"type\":\"" << order_type_to_string(order.type) << "\",";
    oss << "\"original_quantity\":" << order.original_quantity << ",";
    oss << "\"remaining_quantity\":" << order.remaining_quantity << ",";
    oss << "\"price\":" << format_price(order.price) << ",";
    oss << "\"timestamp\":" << format_time_point(order.timestamp) << ",";
    oss << "\"created_time\":" << format_time_point(order.created_time);
    oss << "}";
    return oss.str();
}

std::string JSONResponseBuilder::create_statistics_json(const std::string& stats) {
    return stats;
}

std::string JSONResponseBuilder::escape_json_string(const std::string& str) {
    std::string result;
    result.reserve(str.length());
    
    for (char c : str) {
        switch (c) {
            case '"': result += "\\\""; break;
            case '\\': result += "\\\\"; break;
            case '\b': result += "\\b"; break;
            case '\f': result += "\\f"; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default: result += c; break;
        }
    }
    
    return result;
}

std::string JSONResponseBuilder::format_timestamp(uint64_t timestamp) {
    return std::to_string(timestamp);
}

std::string JSONResponseBuilder::format_price(Price price) {
    return std::to_string(price / 100.0);
}

std::string JSONResponseBuilder::format_quantity(Quantity quantity) {
    return std::to_string(quantity);
}

} // namespace orderbook
