#include "exchange_rates.hpp"
#include <algorithm>
#include <iomanip>
#include <sstream>
#include <cmath>
#include <cctype>

namespace orderbook {

// ExchangeRateService implementation
ExchangeRateService::ExchangeRateService() 
    : auto_update_running_(false)
    , update_interval_(std::chrono::minutes(1))
    , api_timeout_(std::chrono::seconds(30))
    , min_update_interval_(std::chrono::seconds(10)) {
    
    last_update_time_.store(std::chrono::system_clock::now());
    last_api_call_.store(std::chrono::system_clock::now());
}

ExchangeRateService::~ExchangeRateService() {
    stopAutoUpdates();
}

void ExchangeRateService::initialize() {
    initializeDefaultRates();
}

void ExchangeRateService::initializeDefaultRates() {
    std::lock_guard<std::mutex> lock(rates_mutex_);
    
    // Initialize USD as base currency
    auto now = std::chrono::system_clock::now();
    
    // USD to other currencies (as of 2024)
    rates_["USD_INR"] = ExchangeRate(83.25, "default");
    rates_["USD_EUR"] = ExchangeRate(0.92, "default");
    rates_["USD_GBP"] = ExchangeRate(0.79, "default");
    rates_["USD_JPY"] = ExchangeRate(150.50, "default");
    rates_["USD_CNY"] = ExchangeRate(7.23, "default");
    rates_["USD_KRW"] = ExchangeRate(1330.0, "default");
    rates_["USD_SGD"] = ExchangeRate(1.35, "default");
    rates_["USD_AUD"] = ExchangeRate(1.52, "default");
    rates_["USD_CAD"] = ExchangeRate(1.35, "default");
    
    // Inverse rates
    rates_["INR_USD"] = ExchangeRate(1.0 / 83.25, "default");
    rates_["EUR_USD"] = ExchangeRate(1.0 / 0.92, "default");
    rates_["GBP_USD"] = ExchangeRate(1.0 / 0.79, "default");
    rates_["JPY_USD"] = ExchangeRate(1.0 / 150.50, "default");
    rates_["CNY_USD"] = ExchangeRate(1.0 / 7.23, "default");
    rates_["KRW_USD"] = ExchangeRate(1.0 / 1330.0, "default");
    rates_["SGD_USD"] = ExchangeRate(1.0 / 1.35, "default");
    rates_["AUD_USD"] = ExchangeRate(1.0 / 1.52, "default");
    rates_["CAD_USD"] = ExchangeRate(1.0 / 1.35, "default");
    
    // Cross rates
    rates_["INR_EUR"] = ExchangeRate(83.25 / 0.92, "default");
    rates_["INR_GBP"] = ExchangeRate(83.25 / 0.79, "default");
    rates_["EUR_INR"] = ExchangeRate(0.92 / 83.25, "default");
    rates_["GBP_INR"] = ExchangeRate(0.79 / 83.25, "default");
    
    last_update_time_.store(now);
}

double ExchangeRateService::getRate(CurrencyCode from, CurrencyCode to) {
    if (from == to) return 1.0;
    
    std::lock_guard<std::mutex> lock(rates_mutex_);
    
    // Direct rate
    std::string key = generateRateKey(from, to);
    auto it = rates_.find(key);
    if (it != rates_.end() && it->second.is_valid) {
        return it->second.rate;
    }
    
    // Try inverse rate
    std::string inverse_key = generateRateKey(to, from);
    it = rates_.find(inverse_key);
    if (it != rates_.end() && it->second.is_valid) {
        return 1.0 / it->second.rate;
    }
    
    // Calculate cross rate through USD
    return getCrossRate(from, to);
}

double ExchangeRateService::getRate(const std::string& from, const std::string& to) {
    CurrencyCode from_code = parseCurrencyCode(from);
    CurrencyCode to_code = parseCurrencyCode(to);
    return getRate(from_code, to_code);
}

double ExchangeRateService::convert(double amount, CurrencyCode from, CurrencyCode to) {
    if (from == to) return amount;
    
    double rate = getRate(from, to);
    if (rate <= 0) return 0.0;
    
    return amount * rate;
}

double ExchangeRateService::convert(double amount, const std::string& from, const std::string& to) {
    CurrencyCode from_code = parseCurrencyCode(from);
    CurrencyCode to_code = parseCurrencyCode(to);
    return convert(amount, from_code, to_code);
}

void ExchangeRateService::updateRate(CurrencyCode from, CurrencyCode to, double rate, const std::string& source) {
    if (!isValidRate(rate)) return;
    
    updateRateInternal(from, to, rate, source);
    
    // Update inverse rate
    if (rate > 0) {
        updateRateInternal(to, from, 1.0 / rate, source);
    }
}

void ExchangeRateService::updateRate(const std::string& from, const std::string& to, double rate, const std::string& source) {
    CurrencyCode from_code = parseCurrencyCode(from);
    CurrencyCode to_code = parseCurrencyCode(to);
    updateRate(from_code, to_code, rate, source);
}

std::string ExchangeRateService::getCurrencySymbol(CurrencyCode currency) {
    return currency_utils::getCurrencySymbol(currency);
}

std::string ExchangeRateService::getCurrencySymbol(const std::string& currency) {
    CurrencyCode code = parseCurrencyCode(currency);
    return getCurrencySymbol(code);
}

std::string ExchangeRateService::getCurrencyName(CurrencyCode currency) {
    return currency_utils::getCurrencyName(currency);
}

std::string ExchangeRateService::getCurrencyName(const std::string& currency) {
    CurrencyCode code = parseCurrencyCode(currency);
    return getCurrencyName(code);
}

bool ExchangeRateService::isSupported(CurrencyCode currency) {
    return static_cast<uint8_t>(currency) < 10; // 10 supported currencies
}

bool ExchangeRateService::isSupported(const std::string& currency) {
    return isValidCurrencyCode(currency);
}

std::vector<std::string> ExchangeRateService::getSupportedCurrencies() {
    return {"USD", "INR", "EUR", "GBP", "JPY", "CNY", "KRW", "SGD", "AUD", "CAD"};
}

void ExchangeRateService::startAutoUpdates() {
    if (auto_update_running_.load()) return;
    
    auto_update_running_.store(true);
    auto_update_thread_ = std::thread(&ExchangeRateService::autoUpdateThread, this);
}

void ExchangeRateService::stopAutoUpdates() {
    if (!auto_update_running_.load()) return;
    
    auto_update_running_.store(false);
    if (auto_update_thread_.joinable()) {
        auto_update_thread_.join();
    }
}

void ExchangeRateService::setUpdateCallback(std::function<void(CurrencyCode, CurrencyCode, double)> callback) {
    update_callback_ = callback;
}

std::chrono::system_clock::time_point ExchangeRateService::getLastUpdateTime() {
    return last_update_time_.load();
}

void ExchangeRateService::refreshRates() {
    fetchExternalRates();
}

ExchangeRate ExchangeRateService::getRateInfo(CurrencyCode from, CurrencyCode to) {
    std::lock_guard<std::mutex> lock(rates_mutex_);
    
    std::string key = generateRateKey(from, to);
    auto it = rates_.find(key);
    if (it != rates_.end()) {
        return it->second;
    }
    
    return ExchangeRate();
}

bool ExchangeRateService::isValidRate(double rate) {
    return rate > 0 && rate < 1000000; // Reasonable bounds
}

double ExchangeRateService::getCrossRate(CurrencyCode from, CurrencyCode to) {
    if (from == to) return 1.0;
    
    // Calculate through USD
    double from_usd = getRate(from, CurrencyCode::USD);
    double usd_to = getRate(CurrencyCode::USD, to);
    
    if (from_usd > 0 && usd_to > 0) {
        return from_usd * usd_to;
    }
    
    return 0.0;
}

void ExchangeRateService::updateRateInternal(CurrencyCode from, CurrencyCode to, double rate, const std::string& source) {
    std::lock_guard<std::mutex> lock(rates_mutex_);
    
    std::string key = generateRateKey(from, to);
    rates_[key] = ExchangeRate(rate, source);
    
    last_update_time_.store(std::chrono::system_clock::now());
    
    // Call callback if set
    if (update_callback_) {
        update_callback_(from, to, rate);
    }
}

void ExchangeRateService::autoUpdateThread() {
    while (auto_update_running_.load()) {
        try {
            fetchExternalRates();
        } catch (...) {
            // Ignore errors in auto-update thread
        }
        
        // Wait for next update
        std::this_thread::sleep_for(update_interval_);
    }
}

void ExchangeRateService::fetchExternalRates() {
    auto now = std::chrono::system_clock::now();
    auto time_since_last_call = now - last_api_call_.load();
    
    if (time_since_last_call < min_update_interval_) {
        return; // Rate limiting
    }
    
    // TODO: Implement actual API calls to external exchange rate services
    // For now, we'll just simulate some rate changes
    
    std::lock_guard<std::mutex> lock(rates_mutex_);
    
    // Simulate small rate fluctuations
    for (auto& [key, rate] : rates_) {
        if (rate.is_valid && rate.source == "default") {
            // Add small random variation (±0.1%)
            double variation = (rand() % 200 - 100) / 100000.0; // ±0.1%
            rate.rate *= (1.0 + variation);
            rate.timestamp = now;
            rate.source = "auto_update";
        }
    }
    
    last_api_call_.store(now);
    last_update_time_.store(now);
}

CurrencyCode ExchangeRateService::parseCurrencyCode(const std::string& code) {
    std::string upper_code = code;
    std::transform(upper_code.begin(), upper_code.end(), upper_code.begin(), ::toupper);
    
    if (upper_code == "USD") return CurrencyCode::USD;
    if (upper_code == "INR") return CurrencyCode::INR;
    if (upper_code == "EUR") return CurrencyCode::EUR;
    if (upper_code == "GBP") return CurrencyCode::GBP;
    if (upper_code == "JPY") return CurrencyCode::JPY;
    if (upper_code == "CNY") return CurrencyCode::CNY;
    if (upper_code == "KRW") return CurrencyCode::KRW;
    if (upper_code == "SGD") return CurrencyCode::SGD;
    if (upper_code == "AUD") return CurrencyCode::AUD;
    if (upper_code == "CAD") return CurrencyCode::CAD;
    
    return CurrencyCode::USD; // Default to USD
}

std::string ExchangeRateService::currencyCodeToString(CurrencyCode code) {
    switch (code) {
        case CurrencyCode::USD: return "USD";
        case CurrencyCode::INR: return "INR";
        case CurrencyCode::EUR: return "EUR";
        case CurrencyCode::GBP: return "GBP";
        case CurrencyCode::JPY: return "JPY";
        case CurrencyCode::CNY: return "CNY";
        case CurrencyCode::KRW: return "KRW";
        case CurrencyCode::SGD: return "SGD";
        case CurrencyCode::AUD: return "AUD";
        case CurrencyCode::CAD: return "CAD";
        default: return "USD";
    }
}

std::string ExchangeRateService::generateRateKey(CurrencyCode from, CurrencyCode to) {
    return currencyCodeToString(from) + "_" + currencyCodeToString(to);
}

bool ExchangeRateService::isValidCurrencyPair(CurrencyCode from, CurrencyCode to) {
    return from != to && isSupported(from) && isSupported(to);
}

// Currency utility functions implementation
namespace currency_utils {

CurrencyCode stringToCurrencyCode(const std::string& str) {
    return ExchangeRateService::getInstance().parseCurrencyCode(str);
}

std::string currencyCodeToString(CurrencyCode code) {
    return ExchangeRateService::getInstance().currencyCodeToString(code);
}

std::string getCurrencySymbol(CurrencyCode currency) {
    switch (currency) {
        case CurrencyCode::USD: return "$";
        case CurrencyCode::INR: return "₹";
        case CurrencyCode::EUR: return "€";
        case CurrencyCode::GBP: return "£";
        case CurrencyCode::JPY: return "¥";
        case CurrencyCode::CNY: return "¥";
        case CurrencyCode::KRW: return "₩";
        case CurrencyCode::SGD: return "S$";
        case CurrencyCode::AUD: return "A$";
        case CurrencyCode::CAD: return "C$";
        default: return "$";
    }
}

std::string getCurrencyName(CurrencyCode currency) {
    switch (currency) {
        case CurrencyCode::USD: return "US Dollar";
        case CurrencyCode::INR: return "Indian Rupee";
        case CurrencyCode::EUR: return "Euro";
        case CurrencyCode::GBP: return "British Pound";
        case CurrencyCode::JPY: return "Japanese Yen";
        case CurrencyCode::CNY: return "Chinese Yuan";
        case CurrencyCode::KRW: return "South Korean Won";
        case CurrencyCode::SGD: return "Singapore Dollar";
        case CurrencyCode::AUD: return "Australian Dollar";
        case CurrencyCode::CAD: return "Canadian Dollar";
        default: return "US Dollar";
    }
}

std::string formatAmount(double amount, CurrencyCode currency, int decimal_places) {
    std::ostringstream oss;
    oss << getCurrencySymbol(currency);
    
    if (decimal_places >= 0) {
        oss << std::fixed << std::setprecision(decimal_places);
    }
    
    oss << amount;
    return oss.str();
}

double parseAmount(const std::string& str, CurrencyCode currency) {
    try {
        // Remove currency symbol and other non-numeric characters
        std::string clean_str = str;
        std::string symbol = getCurrencySymbol(currency);
        
        // Remove currency symbol
        size_t pos = clean_str.find(symbol);
        if (pos != std::string::npos) {
            clean_str.erase(pos, symbol.length());
        }
        
        // Remove commas and spaces
        clean_str.erase(std::remove(clean_str.begin(), clean_str.end(), ','), clean_str.end());
        clean_str.erase(std::remove(clean_str.begin(), clean_str.end(), ' '), clean_str.end());
        
        return std::stod(clean_str);
    } catch (...) {
        return 0.0;
    }
}

bool isValidCurrencyCode(const std::string& code) {
    if (code.length() != 3) return false;
    
    for (char c : code) {
        if (!std::isalpha(c)) return false;
    }
    
    return true;
}

std::vector<std::pair<std::string, std::string>> getSupportedCurrencyPairs() {
    std::vector<std::pair<std::string, std::string>> pairs;
    std::vector<std::string> currencies = {"USD", "INR", "EUR", "GBP", "JPY"};
    
    for (size_t i = 0; i < currencies.size(); ++i) {
        for (size_t j = i + 1; j < currencies.size(); ++j) {
            pairs.emplace_back(currencies[i], currencies[j]);
        }
    }
    
    return pairs;
}

double calculateCrossRate(double rate1, double rate2) {
    if (rate1 <= 0 || rate2 <= 0) return 0.0;
    return rate1 * rate2;
}

double roundToCurrencyPrecision(double amount, CurrencyCode currency) {
    int precision = getCurrencyPrecision(currency);
    double multiplier = std::pow(10.0, precision);
    return std::round(amount * multiplier) / multiplier;
}

int getCurrencyPrecision(CurrencyCode currency) {
    switch (currency) {
        case CurrencyCode::JPY:
        case CurrencyCode::KRW:
            return 0; // No decimal places
        case CurrencyCode::USD:
        case CurrencyCode::EUR:
        case CurrencyCode::GBP:
        case CurrencyCode::SGD:
        case CurrencyCode::AUD:
        case CurrencyCode::CAD:
            return 2; // 2 decimal places
        case CurrencyCode::INR:
        case CurrencyCode::CNY:
            return 2; // 2 decimal places
        default:
            return 2;
    }
}

} // namespace currency_utils

} // namespace orderbook
