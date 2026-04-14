#ifndef LOCKFREE_SIGNALTREE_HPP
#define LOCKFREE_SIGNALTREE_HPP

#include <string>
#include <vector>
#include <functional>
#include <memory>
#include <atomic>
#include <algorithm>
#include <any>
#include <optional>
#include <chrono>
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <spdlog/spdlog.h>

enum class DataType
{
    dtAny = 0,
    dtnullptr,
    dtchar,
    dtwchar,
    dtUint8,
    dtUint16,
    dtUint32,
    dtUint64,
    dtInt8,
    dtInt16,
    dtInt32,
    dtInt64,
    dtFloat,
    dtDouble,
    dtString,
    dtWString,
    dtUint8vector,
    dtUint16vector,
    dtUint32vector,
    dtUint64vector,
    dtInt8vector,
    dtInt16vector,
    dtInt32vector,
    dtInt64vector,
    dtFloatvector,
    dtDoublevector,
    dtStringvector,
    dtWStringvector,
};

// ============================================================================
// SignalEvent: Generic event data container
// ============================================================================

class SignalEvent
{
public:
    // Default constructor creates an empty event with nullptr data
    SignalEvent() = default;

    // Constructor that detects type and sets DataType accordingly
    explicit SignalEvent(std::any d)
        : data(std::move(d)), datatype(detectDataType(data))
    {
    }

    // User defined constructor with explicit type
    explicit SignalEvent(std::any d, DataType t) : data(std::move(d)), datatype(t) {}

    // Convert the contained data to a byte vector if possible
    [[nodiscard]] std::vector<std::byte> toBytes() const
    {
        if (data.has_value())
        {
            try
            {
                // Attempt to convert to bytes based on detected type
                switch (datatype)
                {
                case DataType::dtchar:
                    return toBytesImpl(std::any_cast<char>(data));
                case DataType::dtwchar:
                    return toBytesImpl(std::any_cast<wchar_t>(data));
                case DataType::dtUint8:
                    return toBytesImpl(std::any_cast<std::uint8_t>(data));
                case DataType::dtUint16:
                    return toBytesImpl(std::any_cast<std::uint16_t>(data));
                case DataType::dtUint32:
                    return toBytesImpl(std::any_cast<std::uint32_t>(data));
                case DataType::dtUint64:
                    return toBytesImpl(std::any_cast<std::uint64_t>(data));
                case DataType::dtInt8:
                    return toBytesImpl(std::any_cast<std::int8_t>(data));
                case DataType::dtInt16:
                    return toBytesImpl(std::any_cast<std::int16_t>(data));
                case DataType::dtInt32:
                    return toBytesImpl(std::any_cast<std::int32_t>(data));
                case DataType::dtInt64:
                    return toBytesImpl(std::any_cast<std::int64_t>(data));
                case DataType::dtFloat:
                    return toBytesImpl(std::any_cast<float>(data));
                case DataType::dtDouble:
                    return toBytesImpl(std::any_cast<double>(data));
                default:
                    throw std::runtime_error("Unsupported type for byte conversion");
                }
            }
            catch (const std::bad_any_cast &)
            {
                throw std::runtime_error("Data type mismatch in byte conversion");
            }
        }
        return {};
    }

    // Accessors
    // Get the raw data as std::any; caller can attempt to cast it
    [[nodiscard]] const std::any &getData() const { return data; }
    // Get the detected DataType enum value
    [[nodiscard]] DataType getDataType() const { return datatype; }
    // Get the actual type_info of the contained data
    [[nodiscard]] std::type_info const &getRealType() const { return data.type(); }

private:
    // Detect the DataType enum value based on the actual type of the std::any
    static DataType detectDataType(const std::any &d)
    {
        if (d.type() == typeid(std::nullptr_t))
            return DataType::dtnullptr;
        if (d.type() == typeid(char))
            return DataType::dtchar;
        if (d.type() == typeid(wchar_t))
            return DataType::dtwchar;
        if (d.type() == typeid(std::uint8_t))
            return DataType::dtUint8;
        if (d.type() == typeid(std::uint16_t))
            return DataType::dtUint16;
        if (d.type() == typeid(std::uint32_t))
            return DataType::dtUint32;
        if (d.type() == typeid(std::uint64_t))
            return DataType::dtUint64;
        if (d.type() == typeid(std::int8_t))
            return DataType::dtInt8;
        if (d.type() == typeid(std::int16_t))
            return DataType::dtInt16;
        if (d.type() == typeid(std::int32_t))
            return DataType::dtInt32;
        if (d.type() == typeid(std::int64_t))
            return DataType::dtInt64;
        if (d.type() == typeid(float))
            return DataType::dtFloat;
        if (d.type() == typeid(double))
            return DataType::dtDouble;
        if (d.type() == typeid(std::string))
            return DataType::dtString;
        if (d.type() == typeid(std::wstring))
            return DataType::dtWString;
        if (d.type() == typeid(std::vector<std::uint8_t>))
            return DataType::dtUint8vector;
        if (d.type() == typeid(std::vector<std::uint16_t>))
            return DataType::dtUint16vector;
        if (d.type() == typeid(std::vector<std::uint32_t>))
            return DataType::dtUint32vector;
        if (d.type() == typeid(std::vector<std::uint64_t>))
            return DataType::dtUint64vector;
        if (d.type() == typeid(std::vector<std::int8_t>))
            return DataType::dtInt8vector;
        if (d.type() == typeid(std::vector<std::int16_t>))
            return DataType::dtInt16vector;
        if (d.type() == typeid(std::vector<std::int32_t>))
            return DataType::dtInt32vector;
        if (d.type() == typeid(std::vector<std::int64_t>))
            return DataType::dtInt64vector;
        if (d.type() == typeid(std::vector<float>))
            return DataType::dtFloatvector;
        if (d.type() == typeid(std::vector<double>))
            return DataType::dtDoublevector;
        if (d.type() == typeid(std::vector<std::string>))
            return DataType::dtStringvector;
        if (d.type() == typeid(std::vector<std::wstring>))
            return DataType::dtWStringvector;
        return DataType::dtAny;
    }

    // Helper template to convert a value to bytes
    template <typename T>
    static std::vector<std::byte> toBytesImpl(const T &value)
    {
        std::vector<std::byte> bytes(sizeof(T));
        std::memcpy(bytes.data(), &value, sizeof(T));
        return bytes;
    }

    // Member variables
    // The actual event data stored as std::any
    std::any data = nullptr;
    // The detected DataType enum value for quick type checks
    DataType datatype = DataType::dtAny;
};

// ============================================================================
// SubscriptionHandle: Opaque handle to unsubscribe a handler
// ============================================================================

class SubscriptionHandle
{
    friend class SignalNode;

public:
    SubscriptionHandle() : node_(nullptr), handler_id_(0) {}
    [[nodiscard]] bool valid() const { return node_.get() != nullptr; }

private:
    SubscriptionHandle(std::shared_ptr<class SignalNode> n, uint64_t id)
        : node_(n), handler_id_(id)
    {
    }

    std::shared_ptr<class SignalNode> node_;
    uint64_t handler_id_;
};

// ============================================================================
// PerformanceMetrics: Tracks CAS retries, emit depth, timing
// ============================================================================

struct PerformanceMetrics
{
    std::atomic<uint64_t> subscribe_cas_retries{0};
    std::atomic<uint64_t> addchild_cas_retries{0};
    std::atomic<uint64_t> removechild_cas_retries{0};
    std::atomic<uint64_t> emit_count{0};
    std::atomic<uint64_t> emit_max_depth{0};
};

// ============================================================================
// SignalNode: Lock-free event tree node
// ============================================================================

class SignalNode : public std::enable_shared_from_this<SignalNode>
{
public:
    using Handler = std::function<void(const SignalEvent &)>;

    // Static performance metrics (shared across all nodes)
    static PerformanceMetrics &globalMetrics()
    {
        static PerformanceMetrics metrics;
        return metrics;
    }

    // Construct a node with optional name; if not provided, generates default
    explicit SignalNode(std::optional<std::string> name = std::nullopt)
        : name_(name.value_or(generateDefaultName())),
          next_handler_id_(1),
          handlers_(std::make_shared<std::vector<std::pair<uint64_t, Handler>>>()),
          children_(std::make_shared<std::vector<std::shared_ptr<SignalNode>>>())
    {
        spdlog::trace("[SignalNode] constructed: '{}'", name_);
    }

    // ========================================================================
    // Public API
    // ========================================================================

    // Subscribe with handler; returns a handle to unsubscribe later
    [[nodiscard]] SubscriptionHandle subscribe(Handler handler)
    {
        spdlog::trace("[SignalNode::subscribe] node='{}'", name_);
        uint64_t handler_id = next_handler_id_.fetch_add(1, std::memory_order_relaxed);

        for (;;)
        {
            auto oldPtr = handlers_.load(std::memory_order_acquire);
            auto newVec = std::make_shared<std::vector<std::pair<uint64_t, Handler>>>(*oldPtr);
            newVec->push_back({handler_id, handler});

            if (handlers_.compare_exchange_weak(
                    oldPtr, newVec,
                    std::memory_order_release,
                    std::memory_order_acquire))
            {
                spdlog::trace("[SignalNode::subscribe] node='{}' handler registered (total={})",
                              name_, newVec->size());
                              
                return SubscriptionHandle(this->shared_from_this(), handler_id);
            }
            globalMetrics().subscribe_cas_retries.fetch_add(1, std::memory_order_relaxed);
        }
    }

    // Unsubscribe a handler using its subscription handle
    [[nodiscard]] bool unsubscribe(const SubscriptionHandle &handle)
    {
        if (!handle.valid() || handle.node_.get() != this)
            return false;

        spdlog::trace("[SignalNode::unsubscribe] node='{}' handler_id={}", name_, handle.handler_id_);

        for (;;)
        {
            auto oldPtr = handlers_.load(std::memory_order_acquire);
            auto newVec = std::make_shared<std::vector<std::pair<uint64_t, Handler>>>(*oldPtr);

            auto it = std::remove_if(newVec->begin(), newVec->end(),
                                     [id = handle.handler_id_](const auto &p)
                                     { return p.first == id; });

            if (it == newVec->end())
            {
                spdlog::trace("[SignalNode::unsubscribe] node='{}' handler_id={} not found",
                              name_, handle.handler_id_);
                return false;
            }

            newVec->erase(it, newVec->end());

            if (handlers_.compare_exchange_weak(
                    oldPtr, newVec,
                    std::memory_order_release,
                    std::memory_order_acquire))
            {
                spdlog::trace("[SignalNode::unsubscribe] node='{}' handler_id={} removed (remaining={})",
                              name_, handle.handler_id_, newVec->size());
                return true;
            }
        }

        spdlog::trace("[SignalNode::unsubscribe] node='{}' handler_id={} failed to remove after retries",
                      name_, handle.handler_id_);

        return false; // Should never reach here
    }

    // Add a child node
    [[nodiscard]] bool addChild(std::shared_ptr<SignalNode> child)
    {
        spdlog::trace("[SignalNode::addChild] parent='{}' child='{}'", name_, child->name_);
        for (;;)
        {
            auto oldPtr = children_.load(std::memory_order_acquire);
            auto newVec = std::make_shared<std::vector<std::shared_ptr<SignalNode>>>(*oldPtr);
            newVec->push_back(child);

            if (children_.compare_exchange_weak(
                    oldPtr, newVec,
                    std::memory_order_release,
                    std::memory_order_acquire))
            {
                spdlog::trace("[SignalNode::addChild] parent='{}' child='{}' added (total children={})",
                              name_, child->name_, newVec->size());
                return true;
            }
            globalMetrics().addchild_cas_retries.fetch_add(1, std::memory_order_relaxed);
        }

        spdlog::trace("[SignalNode::addChild] parent='{}' child='{}' failed to add after retries",
                      name_, child->name_);

        return false; // Should never reach here
    }

    // Remove a child node
    [[nodiscard]] bool removeChild(const std::shared_ptr<SignalNode> &child)
    {
        spdlog::trace("[SignalNode::removeChild] parent='{}' child='{}'", name_, child->name_);
        for (;;)
        {
            auto oldPtr = children_.load(std::memory_order_acquire);
            auto newVec = std::make_shared<std::vector<std::shared_ptr<SignalNode>>>(*oldPtr);

            auto it = std::remove(newVec->begin(), newVec->end(), child);
            if (it == newVec->end())
            {
                spdlog::trace("[SignalNode::removeChild] parent='{}' child='{}' not found",
                              name_, child->name_);
                return false;
            }

            newVec->erase(it, newVec->end());

            if (children_.compare_exchange_weak(
                    oldPtr, newVec,
                    std::memory_order_release,
                    std::memory_order_acquire))
            {
                spdlog::trace("[SignalNode::removeChild] parent='{}' child='{}' removed (remaining={})",
                              name_, child->name_, newVec->size());
                return true;
            }
            globalMetrics().removechild_cas_retries.fetch_add(1, std::memory_order_relaxed);
        }

        spdlog::trace("[SignalNode::removeChild] parent='{}' child='{}' failed to remove after retries",
                      name_, child->name_);

        return false; // Should never reach here
    }

    // Emit event: invoke all handlers on this node, then recurse into children
    void emit(const std::string &message = "")
    {
        emit_impl(std::any(message), 1);
    }

    // Emit with generic any data
    void emitAny(const std::any &data)
    {
        emit_impl(data, 1);
    }

    // Emit with raw bytes
    void emitBytes(std::vector<std::uint8_t> bytes)
    {
        emit_impl(std::any(std::move(bytes)), 1);
    }

    // Get the number of currently subscribed handlers
    [[nodiscard]] size_t getHandlerCount() const
    {
        auto snapshot = handlers_.load(std::memory_order_acquire);
        return snapshot->size();
    }

    // Get a snapshot of current handlers (for testing/debugging)
    [[nodiscard]] std::vector<std::pair<uint64_t, Handler>> getHandlers() const
    {
        auto snapshot = handlers_.load(std::memory_order_acquire);
        return *snapshot;
    }

    // Get the number of current child nodes
    [[nodiscard]] size_t getChildCount() const
    {
        auto snapshot = children_.load(std::memory_order_acquire);
        return snapshot->size();
    }

    // get a snapshot of current child nodes (for testing/debugging)
    [[nodiscard]] std::vector<std::shared_ptr<SignalNode>> getChildren() const
    {
        auto snapshot = children_.load(std::memory_order_acquire);
        return *snapshot;
    }

    // Get node name
    [[nodiscard]] const std::string &getName() const { return name_; }

    // ========================================================================
    // Private Implementation
    // ========================================================================

private:
    static std::string generateDefaultName()
    {
        static std::atomic<uint64_t> counter{0};
        return "node_" + std::to_string(counter.fetch_add(1, std::memory_order_relaxed));
    }

    void emit_impl(const std::any &data, uint64_t depth)
    {
        globalMetrics().emit_count.fetch_add(1, std::memory_order_relaxed);

        // Update max depth
        auto &maxDepth = globalMetrics().emit_max_depth;
        uint64_t current = maxDepth.load(std::memory_order_relaxed);
        while (depth > current && !maxDepth.compare_exchange_weak(
                                      current, depth, std::memory_order_relaxed, std::memory_order_relaxed))
        {
        }

        SignalEvent evt(data);

        // Snapshot handlers
        auto handlersSnapshot = handlers_.load(std::memory_order_acquire);
        spdlog::trace("[SignalNode::emit] node='{}' handlers={}",
                      name_, handlersSnapshot->size());

        for (const auto &[id, handler] : *handlersSnapshot)
        {
            handler(evt);
        }

        // Snapshot children and propagate
        auto childrenSnapshot = children_.load(std::memory_order_acquire);
        spdlog::trace("[SignalNode::emit] node='{}' propagating to {} child(ren)",
                      name_, childrenSnapshot->size());

        for (const auto &child : *childrenSnapshot)
        {
            child->emit_impl(data, depth + 1);
        }
    }
    // Member variables
    // Optional name for debugging; if not provided, a default unique name is generated
    std::string name_;
    // Atomic counter for generating unique handler IDs
    std::atomic<uint64_t> next_handler_id_;
    // Atomic shared_ptr to vector of (handler_id, handler) pairs
    std::atomic<std::shared_ptr<std::vector<std::pair<uint64_t, Handler>>>> handlers_;
    // Atomic shared_ptr to vector of child SignalNode pointers
    std::atomic<std::shared_ptr<std::vector<std::shared_ptr<SignalNode>>>> children_;
};

#endif // LOCKFREE_SIGNALTREE_HPP
